// Nib TV: desk companion for the NM-TV-154. The screens are in app.h; this is the hardware.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LovyanGFX.hpp>
#include <Preferences.h>
#include "app.h"
#include "version.h"
#include "wifi_link.h"

struct Panel : lgfx::LGFX_Device {
  lgfx::Panel_ST7789 panel;
  lgfx::Bus_SPI bus;
  void setup(bool rgbOrder) {
    auto b = bus.config();
    b.spi_host = HSPI_HOST;
    b.spi_mode = 0;
    b.freq_write = 40000000;
    b.pin_sclk = 14;
    b.pin_mosi = 13;
    b.pin_miso = -1;
    b.pin_dc = 2;
    b.dma_channel = SPI_DMA_CH_AUTO;
    bus.config(b);
    panel.setBus(&bus);
    auto p = panel.config();
    p.pin_cs = 15;
    p.pin_rst = -1;
    p.panel_width = 240;
    p.panel_height = 240;
    p.readable = false;
    p.invert = true;
    p.rgb_order = rgbOrder;
    panel.config(p);
    setPanel(&panel);
  }
};

extern const uint8_t artStart[] asm("_binary_art_bin_start");
static const int PIN_BL = 19, PIN_PWR = 21, PIN_TOUCH = 32;  // BL and PWR are active low
static const int BAND = 40;
static Panel lcd;
static Canvas canvas[2];   // one per processor core
static Color *strips[2];    // two bands each; one is drawn while the other is sent
static App app;
static Preferences prefs;
static WifiLink wifi;
static uint32_t flashUntil = 0, frameMs = 0;

static void backlight(uint8_t v) { ledcWrite(0, 255 - v); }

static TaskHandle_t helper, drawer;
static void renderBand(int core, Color *to, int top) {
  canvas[core].px = to;
  canvas[core].top = top;
  app.draw(canvas[core]);
  for (int i = 0; i < 240 * BAND; i++) to[i] = __builtin_bswap16(to[i]);  // the panel wants big-endian
}
static Color *helperTo;
static int helperTop;
static void helperTask(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    renderBand(1, helperTo, helperTop);
    xTaskNotifyGive(drawer);
  }
}
// Draws two bands at once, one on each core.
static void renderPair(int pair, int top) {
  helperTo = strips[pair] + 240 * BAND;
  helperTop = top + BAND;
  xTaskNotifyGive(helper);
  renderBand(0, strips[pair], top);
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}
static void render() {
  uint32_t t0 = millis();
  lcd.startWrite();
  for (int y = 0, pair = 0; y < 240; y += 2 * BAND, pair ^= 1) {
    renderPair(pair, y);
    lcd.waitDMA();  // the other strip has left, so it can be drawn over next
    lcd.pushImageDMA(0, y, 240, 2 * BAND, (const lgfx::swap565_t *)strips[pair]);
  }
  lcd.endWrite();
  frameMs = millis() - t0;
}

static void save() {
  prefs.putUShort("crumbs", app.pet.crumbs);
  prefs.putInt("hop", app.hop.best);
  prefs.putInt("stack", app.stk.best);
  prefs.putInt("screen", app.screen);
  prefs.putBytes("settings", &app.set, sizeof app.set);
  app.dirty = false;
}
static void load() {
  app.pet.crumbs = prefs.getUShort("crumbs", 3);
  app.hop.best = prefs.getInt("hop", 0);
  app.stk.best = prefs.getInt("stack", 0);
  app.screen = constrain(prefs.getInt("screen", 0), 0, S_COUNT - 1);
  size_t saved = prefs.getBytesLength("settings");
  if (saved && saved <= sizeof app.set) prefs.getBytes("settings", &app.set, saved);
  app.set.check();
}

// ---- host link ----
static void applyUpdate(const char *line);

static void wifiReport() {
  Serial.printf("WIFI name=%s ip=%s set=%d rssi=%d\n", wifi.name, WiFi.localIP().toString().c_str(), wifi.configured,
                wifi.up() ? WiFi.RSSI() : 0);
}
// Only ever accepted over the cable.
static void wifiCommand(const char *arg) {
  while (*arg == ' ') arg++;
  if (!strcmp(arg, "status")) return wifiReport();
  if (!strcmp(arg, "off")) {
    prefs.remove("ssid"), prefs.remove("pass"), prefs.remove("key");
    Serial.println("WIFI forgotten");
    delay(100);
    ESP.restart();
  }
  JsonDocument d;
  uint8_t key[32];
  const char *ssid;
  if (deserializeJson(d, arg) || !(ssid = d["ssid"]) || !WifiLink::unhex(d["key"], key, 32)) return;
  prefs.putString("ssid", ssid);
  prefs.putString("pass", d["pass"] | "");
  prefs.putBytes("key", key, 32);
  wifi.begin(prefs);
  wifiReport();
}

static void handleLine(const char *line) {
  app.now = millis();
  if (!strcmp(line, "shot")) {  // dump the screen, for checking from the computer
    Serial.printf("SHOT %d\n", 240 * 240 * 2);
    lcd.waitDMA();
    for (int y = 0; y < 240; y += BAND) {
      renderBand(0, strips[0], y);
      Serial.write((const uint8_t *)strips[0], 240 * BAND * 2);
    }
    Serial.println();
    return;
  }
  if (!strcmp(line, "tap")) {
    app.press();
    app.release(true);
    return;
  }
  if (!strcmp(line, "hold")) return app.longPress();
  if (!strcmp(line, "rgb")) {  // swap red and blue if the colours look wrong
    prefs.putBool("rgb", !prefs.getBool("rgb", false));
    ESP.restart();
  }
  if (!strcmp(line, "info")) {
    Serial.printf("screen=%s heap=%u touch=%d frame=%ums version=%s\n", SCREEN_NAMES[app.screen], ESP.getFreeHeap(),
                  touchRead(PIN_TOUCH), (unsigned)frameMs, NIB_VERSION);
    return;
  }
  if (!strncmp(line, "wifi", 4)) return wifiCommand(line + 4);
  applyUpdate(line);
}

// The same update arrives by cable or by Wi-Fi.
static void applyUpdate(const char *line) {
  JsonDocument d;
  if (deserializeJson(d, line)) return;
  Host &h = app.host;
  bool wasWaiting = app.waiting();
  h.rx = h.epochAt = millis();
  h.epoch = d["time"] | 0u;
  h.cpu = d["cpu"] | 0;
  h.mem = d["mem"] | 0;
  h.temp = d["temp"] | 0;
  h.bat = d["bat"] | -1;
  strlcpy(h.song, d["song"] | "", sizeof h.song);
  strlcpy(h.theme, d["name"] | "", sizeof h.theme);
  h.n = 0;
  for (JsonObject s : d["agents"].as<JsonArray>()) {
    if (h.n == MAX_SESSIONS) break;
    Session &o = h.s[h.n++];
    strlcpy(o.id, s["i"] | "?", sizeof o.id);
    strlcpy(o.name, s["n"] | "?", sizeof o.name);
    strlcpy(o.model, s["m"] | "", sizeof o.model);
    const char *tool = s["t"] | "claude", *state = s["s"] | "idle";
    static const char *const tools[] = {"claude", "codex", "copilot", "gemini", "pi"};
    o.species = SP_SPROUT;
    for (int i = 0; i < 5; i++)
      if (!strcmp(tool, tools[i])) o.species = i;
    o.state = ST_IDLE;
    for (int i = 0; i < ST_COUNT; i++)
      if (!strcmp(state, STATE_KEYS[i])) o.state = i;
    o.stage = constrain(s["x"] | 1, 0, 3);
    o.usage = s["u"] | -1;
    o.reset = s["r"] | 0;
    o.age = s["a"] | 0u;
  }
  for (auto &mt : h.meter) mt = Meter();
  for (JsonObject u : d["usage"].as<JsonArray>()) {
    static const char *const tools[] = {"claude", "codex", "copilot", "gemini", "pi"};
    const char *tool = u["t"] | "";
    for (int i = 0; i < TOOLS; i++)
      if (!strcmp(tool, tools[i])) {
        h.meter[i].shown = true;
        h.meter[i].a = u["a"] | -1;
        h.meter[i].b = u["b"] | -1;
        h.meter[i].ar = u["ar"] | 0;
        h.meter[i].br = u["br"] | 0;
        h.meter[i].count = u["c"] | -1;
      }
  }
  JsonArray c = d["theme"];
  if (c.size() == 8) {
    uint32_t v[8];
    for (int i = 0; i < 8; i++) v[i] = c[i];
    app.pal.set(v);
  }
  // A session that starts waiting brings up a session screen, except mid-game.
  if (!wasWaiting && app.waiting()) {
    if (app.set.flash) flashUntil = millis() + 3000;
    app.showAlert();
  }
}

static void readHost() {
  static char buf[3000];
  static size_t n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      buf[n] = 0;
      if (n) handleLine(buf);
      n = 0;
    } else if (n < sizeof buf - 1) {
      buf[n++] = c;
    }
  }
}

// ---- touch ----
// Games react the moment the finger lands. Elsewhere a tap counts on release.
// Holding fills a ring and then changes screen.
static void readTouch() {
  static float base = 0;
  static bool down = false, held = false;
  static uint32_t downAt = 0, last = 0;
  if (millis() - last < 8) return;
  last = millis();
  int v = touchRead(PIN_TOUCH);
  if (!v) return;
  if (!base) base = v;
  app.now = millis();
  if (!down && v < base * 0.88f) {
    down = true;
    held = false;
    downAt = millis();
    app.press();
  } else if (down && v > base * 0.94f) {
    down = false;
    app.hold = 0;
    app.release(!held && millis() - downAt > 25 && millis() - downAt < 500);
  } else if (down && !held) {
    // A longer hold during a game, where a finger stays down to jump higher.
    uint32_t wait = app.playing() ? 1500 : 800, t = millis() - downAt;
    app.hold = t > 250 ? (float)(t - 250) / (wait - 250) : 0;
    if (t >= wait) {
      held = true;
      app.hold = 0;
      app.hop.release();
      app.longPress();
    }
  }
  if (!down) base += (v - base) * 0.004f;
  if (down && millis() - downAt > 8000) base = v;  // recover from a stuck reading
}

void setup() {
  Serial.setRxBufferSize(4096);
  Serial.begin(460800);
  pinMode(PIN_PWR, OUTPUT);
  digitalWrite(PIN_PWR, LOW);
  ledcSetup(0, 5000, 8);
  ledcAttachPin(PIN_BL, 0);
  backlight(0);
  delay(50);
  for (auto &s : strips) s = (Color *)heap_caps_malloc(240 * 2 * BAND * 2, MALLOC_CAP_DMA);
  for (auto &c : canvas) c.rows = BAND;
  drawer = xTaskGetCurrentTaskHandle();
  xTaskCreatePinnedToCore(helperTask, "draw", 8192, nullptr, 2, &helper, 0);
  prefs.begin("nib");
  lcd.setup(prefs.getBool("rgb", false));
  lcd.init();
  lcd.fillScreen(0);
  touchRead(PIN_TOUCH);  // the first read starts the driver, which resets the timing
  touchSetCycles(0x6000, 0x1000);
  load();
  wifi.begin(prefs);
  app.art = (const Color *)artStart;
  randomSeed(esp_random());
  srand(esp_random());
}

void loop() {
  readHost();
  wifi.poll(applyUpdate);
  app.host.net = !wifi.configured ? "" : wifi.up() ? wifi.name : "joining Wi-Fi";
  readTouch();
  static uint32_t tick = 0, second = 0, saved = 0;
  app.now = millis();
  if (app.now - second >= 1000) {
    second = app.now;
    // a berry for every two minutes something is working for you
    static uint16_t worked = 0;
    if (app.busy() && ++worked >= 120) {
      worked = 0;
      if (app.pet.crumbs < 99) app.pet.crumbs++, app.dirty = true;
    }
  }
  // Fixed 30 steps a second, however long drawing takes.
  if (!tick || app.now - tick > 200) tick = app.now;
  bool moved = false;
  while (app.now - tick >= 33) {
    tick += 33;
    app.step();
    moved = true;
  }
  if (moved) {
    render();
    uint8_t level = app.asleep() ? 6 : app.set.level(app.host.epoch ? app.clock().tm_hour : -1);
    backlight(app.now < flashUntil ? ((app.now / 250) % 2 ? 255 : 40) : level);
  }
  // Saved after a change (not mid-game) and every five minutes, to spare the flash.
  if (!app.playing() && ((app.dirty && app.now - saved > 3000) || app.now - saved > 300000)) {
    saved = app.now;
    save();
  }
}
