// The six screens and everything that moves between them. No hardware in here.
#pragma once
#include "games.h"
#include "nursery.h"

enum Screen { S_STATUS, S_NURSERY, S_DESK, S_HOP, S_STACK, S_FRAME, S_COUNT };
static const char *const SCREEN_NAMES[] = {"Sessions", "Nursery", "Desk", "Hop", "Stack", "Frame"};

struct App {
  Palette pal;
  Host host;
  Pet pet;
  Hop hop;
  Stack stk;
  Nursery nursery;
  const Color *art = nullptr;  // ART_COUNT pictures of 240x240
  int screen = S_STATUS, pic = 0, prevPic = 0;
  uint32_t now = 0, switchedAt = 0, picAt = 0;
  float hold = 0;  // 0..1 towards changing screen
  bool dirty = false;

  App() {
    static const uint32_t c[] = {0x05182e, 0x0a2540, 0xf6dcac, 0x3f8f8a, 0xfaa968, 0xf85525, 0x028391, 0xe97b3c};
    pal.set(c);
  }
  bool online() const { return host.rx && now - host.rx < 8000; }
  int count(int st) const {
    int k = 0;
    if (online())
      for (int i = 0; i < host.n; i++) k += host.s[i].state == st;
    return k;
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
    if (screen == S_HOP) {
      hop.press();
    } else if (screen == S_STACK && stk.press()) {
      dirty = true;
    }
  }
  void release(bool tap) {
    hop.release();
    if (!tap || inGame()) return;
    if (screen == S_NURSERY) nursery.callNext(pet), dirty = true;
    else if (screen == S_FRAME) nextPicture();
  }
  void next() {
    screen = (screen + 1) % S_COUNT;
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
    if (screen == S_FRAME && now - picAt > 20000) nextPicture();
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
    int st = shown ? host.s[0].state : ST_IDLE;
    bool wait = st == ST_REPLY, work = st == ST_WORKING || st == ST_THINKING || st == ST_TIDYING;
    Color col = shown ? stateColor(pal, st) : pal.muted;
    float pulse = 0.5f + 0.5f * sinf(now / 220.0f);
    cv.gradient(0, 240, wait ? mix(pal.bg, pal.bad, 40 + (int)(70 * pulse)) : pal.bg, mix(pal.bg, 0, 60));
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
    static const Mood moods[] = {M_ALARM, M_SLEEPY, M_HURT, M_DIZZY, M_BUSY, M_THINK, M_BUSY, M_HAPPY, M_IDLE};
    NibLook n{120, 106, 32, shown ? host.s[0].stage : 1, shown ? moods[st] : online() ? M_IDLE : M_SLEEPY, now};
    if (shown) n.species = host.s[0].species, n.tint = modelColor(n.species, host.s[0].model);
    if (wait) n.y -= fabsf(sinf(now / 180.0f)) * 7;
    drawNib(cv, pal, n);

    char b[32];
    clockText(b, sizeof b);
    cv.right(F_CAPTION, b, 228, 12, pal.muted);
    if (shown > 3) {
      snprintf(b, sizeof b, "+%d", shown - 3);
      cv.text(F_CAPTION, b, 12, 12, pal.muted);
    }
    const char *head = !online() ? "Offline" : !shown ? "All quiet" : st == ST_DONE ? "All done" : STATE_WORDS[st];
    cv.center(F_TITLE, head, 120, 140, wait ? pal.fg : col);
    if (!shown) {
      cv.center(F_CAPTION, online() ? "No sessions open" : "Waiting for the computer", 120, 182, pal.muted);
      return;
    }
    for (int i = 0; i < shown && i < 3; i++) {
      const Session &q = host.s[i];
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

  void drawDesk(Canvas &cv) const {
    int w = themePicture();
    if (w >= 0 && art) cv.picture(art + w * 57600);
    else cv.gradient(0, 240, mix(pal.bg, pal.accent, 50), pal.bg);
    cv.gradient(0, 120, pal.bg, pal.bg, 215, 90);
    cv.gradient(120, 240, pal.bg, pal.bg, 90, 190);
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
    cv.round(10, 108, 220, 76, 16, pal.bg, 215);
    gauge(cv, 50, "CPU", online() ? host.cpu : 0, "%", pal.accent);
    gauge(cv, 120, "Memory", online() ? host.mem : 0, "%", pal.good);
    gauge(cv, 190, "Temp C", online() ? host.temp : 0, "", host.temp > 80 ? pal.bad : pal.warn);
    cv.round(10, 192, 220, 38, 14, pal.bg, 215);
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
      default: drawFrame(cv);
    }
    if (screen != S_STATUS && screen != S_NURSERY && waiting()) {
      for (int i = 0; i < host.n; i++)
        if (host.s[i].state == ST_REPLY) {
          char b[48];
          snprintf(b, sizeof b, "%.16s needs you", host.s[i].name);
          float w = Canvas::width(F_CAPTION, b) + 28;
          float y = playing() ? 214 : 8;
          cv.round(120 - w / 2, y, w, 24, 12, pal.bad);
          cv.center(F_CAPTION, b, 120, y + 6, 0xFFFF);
          break;
        }
    }
    uint32_t since = now - switchedAt;
    if (switchedAt && since < 1300) {  // where you are among the six screens
      int a = since < 900 ? 255 : 255 * (1300 - since) / 400;
      cv.round(58, 92, 124, 56, 18, pal.bg, a);
      cv.center(F_BODY, SCREEN_NAMES[screen], 120, 105, pal.fg, a);
      for (int i = 0; i < S_COUNT; i++)
        cv.round(83 + i * 13 - (i == screen ? 2 : 0), 131, i == screen ? 10 : 6, 6, 3, i == screen ? pal.accent : pal.muted, a);
    }
    if (hold > 0) {  // the hold is registering
      cv.circle(120, 120, 34, pal.bg, 230);
      cv.arc(120, 120, 25, 6, 0, 1, pal.surface);
      cv.arc(120, 120, 25, 6, 0, hold, pal.accent);
      cv.triangle(114, 110, 114, 130, 131, 120, pal.fg);
    }
  }
};
