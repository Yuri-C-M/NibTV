// The screens and everything that moves between them. No hardware in here.
#pragma once
#include "games.h"
#include "nursery.h"
#include "settings.h"

enum Screen { S_STATUS, S_NURSERY, S_DESK, S_HOP, S_STACK, S_FRAME, S_SETTINGS, S_COUNT };
static const char *const SCREEN_NAMES[] = {"Sessions", "Nursery", "Desk", "Hop", "Stack", "Frame", "Settings"};

struct App {
  Palette pal;      // the colours in use
  Palette hostPal;  // the computer's, used while the theme setting is "Computer"
  Host host;
  Pet pet;
  Hop hop;
  Stack stk;
  Nursery nursery;
  Settings set;
  Menu menu;
  const Color *art = nullptr;  // ART_COUNT pictures of 240x240
  int screen = S_STATUS, pic = 0, prevPic = 0;
  uint32_t now = 0, switchedAt = 0, picAt = 0, touchedAt = 0;
  int page = 0;  // which three sessions the list shows
  uint32_t pagedAt = 0;
  float hold = 0;  // 0..1 towards changing screen
  bool dirty = false, waking = false;

  App() {
    static const uint32_t c[] = {0x05182e, 0x0a2540, 0xf6dcac, 0x3f8f8a, 0xfaa968, 0xf85525, 0x028391, 0xe97b3c};
    hostPal.set(c);
    applyTheme();
  }
  // Call after the theme setting or the computer's colours change.
  void applyTheme() {
    if (set.theme) pal.set(THEMES[set.theme - 1].c);
    else pal = hostPal;
  }
  bool online() const { return host.rx && now - host.rx < 8000; }
  int count(int st) const {
    int k = 0;
    if (online())
      for (int i = 0; i < host.n; i++) k += host.s[i].state == st;
    return k;
  }
  // Nothing from the computer and nobody touching it for five minutes.
  bool asleep() const {
    const uint32_t AFTER = 300000;
    return set.sleep && !playing() && now - host.rx > AFTER && now - touchedAt > AFTER;
  }
  bool waiting() const { return count(ST_REPLY) > 0; }
  bool busy() const { return count(ST_WORKING) || count(ST_THINKING) || count(ST_TIDYING); }
  bool inGame() const { return screen == S_HOP || screen == S_STACK; }
  bool playing() const { return (screen == S_HOP && hop.playing()) || (screen == S_STACK && stk.playing()); }

  struct tm clock() const {
    time_t t = host.epoch + (now - host.epochAt) / 1000;  // the host sends local time
    struct tm tm;
    gmtime_r(&t, &tm);
    return tm;
  }
  void clockText(char *b, size_t n) const {
    if (!host.epoch) {
      snprintf(b, n, "--:--");
      return;
    }
    struct tm tm = clock();
    snprintf(b, n, "%02d:%02d", tm.tm_hour, tm.tm_min);
  }

  // ---- input ----
  void press() {
    waking = asleep();  // a touch on a dark screen only wakes it
    touchedAt = now;
    if (waking) return;
    if (screen == S_HOP) {
      hop.press();
    } else if (screen == S_STACK && stk.press()) {
      dirty = true;
    }
  }
  void release(bool tap) {
    hop.release();
    bool woke = waking;
    waking = false;
    if (!tap || inGame() || woke) return;
    if (screen == S_SETTINGS) menu.editing ? menu.down(now) : menu.open(now);
    else if (screen == S_NURSERY) nursery.callNext(pet), dirty = true;
    else if (screen == S_FRAME) nextPicture();
    else if (screen == S_STATUS && online()) page = (page + 1) % pages(), pagedAt = now;
  }
  int pages() const { return host.n > 3 ? (host.n + 2) / 3 : 1; }
  bool shown(int s) const { return s == S_SETTINGS || (set.screens >> s & 1); }
  // A long hold: the next screen, or a change while editing the settings.
  void longPress() {
    if (waking) return;
    if (screen == S_SETTINGS && menu.editing) {
      menu.change(set, now);
      applyTheme();
      dirty = true;
    } else {
      next();
    }
  }
  // Where an alert should take you: the first session screen that is switched on.
  void showAlert() {
    if (playing() || screen == S_NURSERY) return;
    int to = shown(S_STATUS) ? S_STATUS : shown(S_NURSERY) ? S_NURSERY : screen;
    if (to != screen) screen = to, switchedAt = 0, menu.editing = false;
  }
  void next() {
    menu.editing = false;
    page = 0;
    do screen = (screen + 1) % S_COUNT;
    while (!shown(screen));
    switchedAt = now;
    hop.state = Hop::READY;
    stk.state = Stack::READY;
    stk.reset();
    picAt = now;
    prevPic = pic;
    dirty = true;
  }
  void nextPicture() {
    prevPic = pic;
    pic = (pic + 1) % ART_COUNT;
    picAt = now;
  }

  // 30 times a second.
  void step() {
    nursery.sync(host.s, online() ? host.n : 0);
    for (int i = 0; i < TOOLS; i++) nursery.meter[i] = host.meter[i];
    nursery.step();
    if (screen == S_HOP && hop.step()) {
      pet.crumbs = pet.crumbs + hop.crumbs > 99 ? 99 : pet.crumbs + hop.crumbs;
      dirty = true;
    }
    if (screen == S_STACK) stk.step();
    if (screen == S_FRAME && now - picAt > set.slideMs()) nextPicture();
    if (menu.editing && now - menu.touched > 20000) menu.editing = false;
    // back to the most urgent ones after a while, or when the list has shrunk
    if (page && (page >= pages() || now - pagedAt > 10000)) page = 0;
  }

  // The wallpaper that belongs to the computer's current theme, if it is in the pack.
  int themePicture() const {
    for (int i = 0; i < ART_COUNT; i++)
      if (!strcmp(ART[i].theme, host.theme)) return i;
    return -1;
  }

  // ---- screens ----
  // The list arrives sorted by urgency, so the first entry is the one to show.
  void drawStatus(Canvas &cv) const {
    int shown = online() ? host.n : 0;
    int st = shown ? int(host.s[0].state) : int(ST_IDLE);
    bool wait = st == ST_REPLY, work = st == ST_WORKING || st == ST_THINKING || st == ST_TIDYING;
    Color col = shown ? stateColor(pal, st) : pal.muted;
    float pulse = 0.5f + 0.5f * sinf(now / 220.0f);
    cv.gradient(0, 240, wait ? mix(pal.bg, pal.bad, 40 + (int)(70 * pulse)) : pal.bg, pal.deep);
    cv.glow(120, 74, 92, col, work ? 90 + (int)(30 * sinf(now / 500.0f)) : 85);
    cv.arc(120, 74, 56, 5, 0, 1, pal.surface);
    if (work) {
      float a = fmodf(now / (st == ST_THINKING ? 2600.0f : 1400.0f), 1.0f);
      cv.arc(120, 74, 56, 5, a, 0.22f + 0.08f * sinf(now / 450.0f), pal.accent);
    } else if (wait) {
      cv.arc(120, 74, 56, 4 + 4 * pulse, 0, 1, pal.bad);
    } else if (shown && st != ST_IDLE) {
      cv.arc(120, 74, 56, 5, 0, 1, col);
    }
    NibLook n{120, 106, 32, shown ? int(host.s[0].stage) : 1, shown ? STATE_MOODS[st] : online() ? M_IDLE : M_SLEEPY, now};
    if (shown) n.species = host.s[0].species, n.tint = modelColor(n.species, host.s[0].model);
    if (wait) n.y -= fabsf(sinf(now / 180.0f)) * 7;
    drawNib(cv, pal, n);

    char b[48];
    clockText(b, sizeof b);
    cv.right(F_CAPTION, b, 228, 12, pal.muted);
    if (shown > 3) {
      int first = page * 3 + 1, last = first + 2 < shown ? first + 2 : shown;
      if (first == last) snprintf(b, sizeof b, "%d of %d", first, shown);
      else snprintf(b, sizeof b, "%d-%d of %d", first, last, shown);
      cv.text(F_CAPTION, b, 12, 12, pal.muted);
    }
    const char *head = !online() ? "Offline" : !shown ? "All quiet" : st == ST_DONE ? "All done" : STATE_WORDS[st];
    cv.center(F_TITLE, head, 120, 140, wait ? pal.fg : col);
    if (!shown) {
      cv.center(F_CAPTION, online() ? "No sessions open" : "Waiting for the computer", 120, 182, pal.muted);
      if (!online() && host.net[0]) cv.center(F_CAPTION, host.net, 120, 204, pal.muted);
      return;
    }
    for (int i = 0; i < 3 && page * 3 + i < shown; i++) {
      const Session &q = host.s[page * 3 + i];
      int y = 170 + i * 23;
      cv.round(10, y, 220, 21, 10.5f, q.state == ST_REPLY ? mix(pal.surface, pal.bad, 90) : pal.surface);
      cv.circle(22, y + 10.5f, 5, modelColor(q.species, q.model));
      cv.fitted(F_CAPTION, q.name, 33, y + 5, 115, pal.fg);
      static const char *const shortWord[] = {"reply", "no usage", "error", "stalled", "working", "thinking", "tidying", "done", "idle"};
      cv.right(F_CAPTION, shortWord[q.state], 220, y + 5, stateColor(pal, q.state));
    }
  }

  void gauge(Canvas &cv, int x, const char *label, int value, const char *unit, Color c) const {
    cv.arc(x, 143, 26, 6, 0.625f, 0.75f, pal.surface);
    cv.arc(x, 143, 26, 6, 0.625f, 0.75f * clamp01(value / 100.0f), c);
    char b[12];
    snprintf(b, sizeof b, "%d%s", value, unit);
    cv.center(F_CAPTION, b, x, 138, pal.fg);
    cv.center(F_CAPTION, label, x, 165, pal.muted);
  }

  // Drawn from the theme's colours, so it costs no flash.
  void landscape(Canvas &cv) const {
    cv.gradient(0, 240, pal.bg, mix(pal.bg, pal.accent, 140));
    Color sun = pal.dark ? mix(pal.warn, pal.accent, 128) : hex(0xffc85c);  // a light sky wants a real yellow
    cv.glow(219, 44, 36, sun, 90);
    cv.circle(219, 44, 13, sun);  // in the corner, clear of the clock and date
    Color far = mix(pal.bg, pal.good, 120), near = mix(pal.bg, pal.good, 200);
    cv.triangle(-60, 240, 62, 112, 184, 240, far);
    cv.triangle(80, 240, 190, 142, 300, 240, far);
    cv.triangle(-30, 240, 112, 168, 254, 240, near);
  }

  void drawDesk(Canvas &cv) const {
    int w = set.theme ? -1 : themePicture();
    bool photo = w >= 0 && art;
    if (photo) {  // dimmed so that the text stays readable
      cv.picture(art + w * 57600);
      cv.gradient(0, 120, pal.bg, pal.bg, 215, 90);
      cv.gradient(120, 240, pal.bg, pal.bg, 90, 190);
    } else {
      landscape(cv);
    }
    int card = photo ? 215 : 165;
    char b[40];
    clockText(b, sizeof b);
    cv.center(F_HUGE, b, 121, 24, 0, 110);
    cv.center(F_HUGE, b, 120, 22, pal.fg);
    if (host.epoch) {
      static const char *const D[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
      static const char *const M[] = {"January", "February", "March", "April", "May", "June", "July", "August",
                                      "September", "October", "November", "December"};
      struct tm tm = clock();
      snprintf(b, sizeof b, "%s, %d %s", D[tm.tm_wday], tm.tm_mday, M[tm.tm_mon]);
      cv.center(F_BODY, b, 120, 82, pal.fg, 220);
    }
    cv.round(10, 108, 220, 76, 16, pal.bg, card);
    gauge(cv, 50, "CPU", online() ? host.cpu : 0, "%", pal.accent);
    gauge(cv, 120, "Memory", online() ? host.mem : 0, "%", pal.good);
    gauge(cv, 190, "Temp C", online() ? host.temp : 0, "", host.temp > 80 ? pal.bad : pal.warn);
    cv.round(10, 192, 220, 38, 14, pal.bg, card);
    if (online() && host.song[0]) {
      for (int i = 0; i < 4; i++) {
        float h = 5 + 13 * fabsf(sinf(now / (150.0f + i * 37) + i * 1.7f));
        cv.round(22 + i * 6, 220 - h, 4, h, 2, pal.accent);
      }
      cv.marquee(F_BODY, host.song, 54, 204, 164, pal.fg, now);
    } else if (online() && host.bat >= 0) {
      cv.text(F_CAPTION, "Battery", 24, 206, pal.muted);
      cv.round(86, 208, 96, 7, 3.5f, pal.surface);
      cv.round(86, 208, 96 * clamp01(host.bat / 100.0f), 7, 3.5f, host.bat < 20 ? pal.bad : pal.good);
      snprintf(b, sizeof b, "%d%%", host.bat);
      cv.right(F_CAPTION, b, 218, 206, pal.fg);
    } else {
      cv.center(F_CAPTION, "No link to the computer", 120, 206, pal.muted);
    }
  }

  void drawNursery(Canvas &cv) const {
    int hour = host.epoch ? clock().tm_hour : 12;
    nursery.draw(cv, pal, hour, now);
    if (!nursery.n) {  // the house creature keeps the place warm
      NibLook n{120, 190, 30, 1, online() ? M_IDLE : M_SLEEPY, now};
      drawNib(cv, pal, n);
      cv.round(36, 206, 168, 26, 13, pal.bg, 225);
      cv.center(F_CAPTION, online() ? "No sessions open" : "No link to computer", 120, 213, pal.muted);
    }
    // what is going on, in one line
    int need = count(ST_REPLY), work = count(ST_WORKING) + count(ST_THINKING) + count(ST_TIDYING);
    int stuck = count(ST_LIMIT) + count(ST_STALLED) + count(ST_ERROR);
    char b[48];
    if (need) snprintf(b, sizeof b, "%d needs you", need);
    else if (stuck) snprintf(b, sizeof b, "%d stuck  %d working", stuck, work);
    else if (work) snprintf(b, sizeof b, "%d working", work);
    else snprintf(b, sizeof b, nursery.n ? "Playtime" : "Nursery");
    float w = Canvas::width(F_CAPTION, b) + 26;
    cv.round(120 - w / 2, 6, w, 24, 12, need ? pal.bad : pal.bg, need ? 255 : 210);
    cv.center(F_CAPTION, b, 120, 12, need ? rgb(255, 255, 255) : pal.fg);
  }

  void drawFrame(Canvas &cv) const {
    if (!art) return cv.clear(pal.bg);
    uint32_t age = now - picAt;
    if (age < 600) {
      cv.picture(art + prevPic * 57600);
      cv.picture(art + pic * 57600, age * 255 / 600);
    } else {
      cv.picture(art + pic * 57600);
    }
    cv.gradient(150, 240, 0, 0, 0, 190);
    char b[16];
    clockText(b, sizeof b);
    cv.text(F_TITLE, b, 14, 196, 0xFFFF);
    cv.text(F_CAPTION, ART[pic].title, 14, 222, 0xFFFF, 190);
  }

  void draw(Canvas &cv) const {
    switch (screen) {
      case S_STATUS: drawStatus(cv); break;
      case S_NURSERY: drawNursery(cv); break;
      case S_DESK: drawDesk(cv); break;
      case S_HOP: hop.draw(cv, pal, 2, now); break;
      case S_STACK: stk.draw(cv, pal, now); break;
      case S_SETTINGS: menu.draw(cv, pal, set, SCREEN_NAMES, host.net); break;
      default: drawFrame(cv);
    }
    if (screen != S_STATUS && screen != S_NURSERY && waiting()) {
      for (int i = 0; i < host.n; i++)
        if (host.s[i].state == ST_REPLY) {
          char b[48];
          int n = strlen(host.s[i].name);
          if (n > 16) {  // cut a long title at a tidy place
            for (n = 14; n > 1 && host.s[i].name[n - 1] == ' '; n--) {}
            snprintf(b, sizeof b, "%.*s.. needs you", n, host.s[i].name);
          } else {
            snprintf(b, sizeof b, "%s needs you", host.s[i].name);
          }
          float w = Canvas::width(F_CAPTION, b) + 28;
          float y = playing() ? 214 : screen == S_DESK ? 204 : 8;  // clear of the desk's clock
          cv.round(120 - w / 2, y, w, 24, 12, pal.bad);
          cv.center(F_CAPTION, b, 120, y + 6, 0xFFFF);
          break;
        }
    }
    uint32_t since = now - switchedAt;
    if (switchedAt && since < 1300) {  // where you are among the screens
      int a = since < 900 ? 255 : 255 * (1300 - since) / 400;
      cv.round(58, 92, 124, 56, 18, pal.bg, a);
      cv.center(F_BODY, SCREEN_NAMES[screen], 120, 105, pal.fg, a);
      int dots = 0, at = 0;
      for (int i = 0; i < S_COUNT; i++) dots += shown(i);
      for (int i = 0; i < S_COUNT; i++) {
        if (!shown(i)) continue;
        cv.round(120 - dots * 6.5f + at++ * 13 + (i == screen ? 0 : 2), 131, i == screen ? 10 : 6, 6, 3,
                 i == screen ? pal.accent : pal.muted, a);
      }
    }
    if (hold > 0) {  // the hold is registering
      cv.circle(120, 120, 34, pal.bg, 230);
      cv.arc(120, 120, 25, 6, 0, 1, pal.surface);
      cv.arc(120, 120, 25, 6, 0, hold, pal.accent);
      if (screen == S_SETTINGS && menu.editing) cv.circle(120, 120, 7, pal.fg);
      else cv.triangle(114, 110, 114, 130, 131, 120, pal.fg);
    }
  }
};
