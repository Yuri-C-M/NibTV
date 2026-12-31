// Tests for what one touch pad does. Built and run by tools/check.sh.
#include <assert.h>
#include <stdio.h>
#ifndef constrain
#define constrain(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#endif
#include "app.h"
#include "update.h"

static void tap(App &a) { a.press(), a.release(true); }

int main() {
  static App a;
  a.now = 1000;
  // holding walks through every screen and round again
  for (int i = 1; i <= S_COUNT; i++) a.longPress(), assert(a.screen == i % S_COUNT);

  // on the settings screen a hold still moves on, until a tap starts editing
  a.screen = S_SETTINGS;
  tap(a);
  assert(a.menu.editing && a.menu.row == 0);
  a.longPress();  // the theme is first, and shows at once
  assert(a.screen == S_SETTINGS && a.set.theme == 1 && a.pal.bg == hex(THEMES[0].c[0]));
  tap(a), a.longPress();
  assert(a.set.brightness == 3);
  for (int i = 0; i < 5; i++) tap(a);  // down to "Show Sessions"
  a.longPress();
  assert(!a.shown(S_STATUS));

  // the last screen that is left cannot be switched off
  for (int i = 1; i < Menu::SCREENS; i++) tap(a), a.longPress();
  assert(a.set.screens == 1 << (Menu::SCREENS - 1));

  tap(a);  // "Done"
  a.longPress();
  assert(!a.menu.editing);
  a.longPress();  // hidden screens are skipped
  assert(a.screen == S_FRAME);

  // editing closes by itself
  a.screen = S_SETTINGS, tap(a);
  a.now += 21000, a.step();
  assert(!a.menu.editing);

  // night dimming only after ten, and only when the time is known
  Settings s;
  assert(s.level(12) == 200 && s.level(23) == 25 && s.level(-1) == 200);
  s.night = 0;
  assert(s.level(23) == 200);

  // it sleeps only when the computer and you have both been away, and a touch wakes it
  static App b;
  b.now = 299000;
  assert(!b.asleep());
  b.now = 400000;
  assert(b.asleep());
  b.host.rx = b.now - 1000;
  assert(!b.asleep());
  b.host.rx = 0;
  b.screen = S_HOP;
  tap(b);  // wakes the screen and nothing else
  assert(!b.asleep() && b.hop.state == Hop::READY);
  tap(b);
  assert(b.hop.state == Hop::RUN);
  b.screen = S_STATUS, b.hop.state = Hop::READY;
  b.now += 301000;
  b.set.sleep = 0;
  assert(!b.asleep());

  // a tap pages through a long session list, and it goes back by itself
  static App c;
  c.now = 1000, c.host.rx = 900, c.host.n = 7;
  tap(c), assert(c.page == 1);
  tap(c), assert(c.page == 2);
  tap(c), assert(c.page == 0);
  tap(c);
  c.now += 11000, c.host.rx = c.now, c.step();
  assert(c.page == 0);
  tap(c), c.host.n = 2, c.step();
  assert(c.page == 0);

  // "needs you" is noticed even when the app's clock is a frame behind, as it is over Wi-Fi
  static App d;
  d.screen = S_DESK, d.now = 5000;
  assert(takeUpdate(d, "{\"time\":1,\"agents\":[{\"s\":\"reply\"}]}", 5040));
  assert(d.screen == S_STATUS && d.waiting());
  assert(!takeUpdate(d, "{\"time\":2,\"agents\":[{\"s\":\"reply\"}]}", 6000));  // only once
  assert(!takeUpdate(d, "not an update", 7000));

  // a chosen theme stays when the computer sends its colours, and "Computer" goes back to them
  static App e;
  const char *colours = "{\"time\":1,\"theme\":[1118481,2236962,16777215,8947848,16711680,16711680,65280,16776960]}";
  e.set.theme = 2, e.applyTheme();
  takeUpdate(e, colours, 100);
  assert(e.pal.bg == hex(THEMES[1].c[0]));
  e.set.theme = 0, e.applyTheme();
  assert(e.pal.bg == hex(0x111111));

  // damaged storage is made safe
  Settings bad;
  bad.brightness = 250, bad.screens = 0;
  bad.check();
  assert(bad.brightness < 4 && bad.screens == 0x3F);
  puts("touch and settings tests pass");
}
