// The message the computer sends once a second, by cable or Wi-Fi: one line of JSON.
// No hardware in here, so tests/test_update.cpp can feed it what the bridge really sends.
//
//   time    local time as a Unix timestamp (required; anything without it is ignored)
//   cpu mem temp bat    percentages and degrees C; bat is -1 without a battery
//   song    what is playing          name    theme name, picks the desk wallpaper
//   theme   8 colours as 0xRRGGBB
//   agents  up to 8, most urgent first: i id, t tool, m model, n title, s state,
//           a seconds in that state, x growth 0-3, u percent used, r minutes to reset
//   usage   per tool: t tool, a short-window percent, ar its minutes to reset,
//           b and br the same for the long window, c a plain count; -1 means unknown
#pragma once
#include <ArduinoJson.h>
#include "nib.h"

inline int toolIndex(const char *tool) {
  for (int i = 0; i < TOOLS; i++)
    if (!strcmp(tool, TOOL_KEYS[i])) return i;
  return -1;
}

// Returns false, changing nothing, when the line is not an update.
inline bool applyUpdate(const char *line, Host &h, Palette &pal, uint32_t ms) {
  JsonDocument d;
  if (deserializeJson(d, line) || !d["time"].is<uint32_t>()) return false;
  h.rx = h.epochAt = ms;
  h.epoch = d["time"];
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
    int tool = toolIndex(s["t"] | "claude");
    o.species = tool < 0 ? SP_SPROUT : tool;
    const char *state = s["s"] | "idle";
    o.state = ST_IDLE;
    for (int i = 0; i < ST_COUNT; i++)
      if (!strcmp(state, STATE_KEYS[i])) o.state = i;
    o.stage = constrain(s["x"] | 1, 0, 3);
    o.usage = s["u"] | -1;
    o.reset = s["r"] | 0;
    o.age = s["a"] | 0u;
  }
  for (auto &m : h.meter) m = Meter();
  for (JsonObject u : d["usage"].as<JsonArray>()) {
    int i = toolIndex(u["t"] | "");
    if (i < 0) continue;
    Meter &m = h.meter[i];
    m.shown = true;
    m.a = u["a"] | -1;
    m.b = u["b"] | -1;
    m.ar = u["ar"] | 0;
    m.br = u["br"] | 0;
    m.count = u["c"] | -1;
  }
  JsonArray c = d["theme"];
  if (c.size() == 8) {
    uint32_t v[8];
    for (int i = 0; i < 8; i++) v[i] = c[i];
    pal.set(v);
  }
  return true;
}

// Takes an update into the app. Returns true when a session has just started waiting for you.
// The app's clock is moved up to ms first: it may be a frame old, and a message stamped later
// than "now" would look ancient.
template <class A>
bool takeUpdate(A &app, const char *line, uint32_t ms) {
  app.now = ms;
  bool wasWaiting = app.waiting();
  if (!applyUpdate(line, app.host, app.hostPal, ms)) return false;
  app.applyTheme();
  if (wasWaiting || !app.waiting()) return false;
  app.showAlert();  // brings up a session screen, except mid-game
  return true;
}
