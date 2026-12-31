// Renders every screen on the computer, with the same drawing code as the board.
// g++ -O2 -Isrc tools/sim.cpp -o /tmp/sim && /tmp/sim art.bin outdir
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include "app.h"

static std::string out;
static std::vector<Color> art;

static void save(const App &app, const char *name) {
  static Color band[240 * 40];
  std::vector<uint8_t> img;
  Canvas cv;
  cv.px = band;
  for (cv.top = 0; cv.top < 240; cv.top += cv.rows) {
    app.draw(cv);
    for (int i = 0; i < 240 * cv.rows; i++) {
      Color c = band[i];
      img.push_back((c >> 11) * 255 / 31);
      img.push_back((c >> 5 & 63) * 255 / 63);
      img.push_back((c & 31) * 255 / 31);
    }
  }
  FILE *f = fopen((out + "/" + name + ".ppm").c_str(), "wb");
  fprintf(f, "P6 240 240 255\n");
  fwrite(img.data(), 1, img.size(), f);
  fclose(f);
}

int main(int, char **argv) {
  FILE *f = fopen(argv[1], "rb");
  art.resize(ART_COUNT * 57600);
  if (fread(art.data(), 2, art.size(), f) != art.size()) return 1;
  fclose(f);
  out = argv[2];
  static App app;
  app.art = art.data();
  app.now = 100000;
  Host &h = app.host;
  h.rx = h.epochAt = app.now;
  h.epoch = 1798716780;
  h.cpu = 37, h.mem = 62, h.temp = 58, h.bat = 84;
  snprintf(h.song, sizeof h.song, "A Song - Some Artist");
  auto who = [](const char *id, const char *name, const char *model, uint8_t species, uint8_t state, int usage = -1, int reset = 0) {
    Session q = {};
    snprintf(q.id, sizeof q.id, "%s", id), snprintf(q.name, sizeof q.name, "%s", name), snprintf(q.model, sizeof q.model, "%s", model);
    q.species = species, q.state = state, q.stage = 2, q.usage = usage, q.reset = reset, q.age = 42;
    return q;
  };
  auto run = [&](int steps) {
    for (int i = 0; i < steps; i++) app.now += 33, h.rx = app.now, app.step();
  };
  h.s[0] = who("a", "Build the parser", "Sonnet 5.6", SP_SPROUT, ST_WORKING);
  h.s[1] = who("b", "Write the docs", "Opus 5.6", SP_SPROUT, ST_THINKING);
  h.s[2] = who("c", "Fix the login page", "GPT 6.3-astra", SP_BOLT, ST_DONE, 86, 243);
  h.n = 3, run(120);
  save(app, "01-working");
  h.s[0] = who("c", "Fix the login page", "GPT 6.3-astra", SP_BOLT, ST_REPLY, 86, 243);
  h.s[1] = who("a", "Build the parser", "Sonnet 5.6", SP_SPROUT, ST_WORKING);
  h.s[2] = who("b", "Write the docs", "Opus 5.6", SP_SPROUT, ST_LIMIT, 100, 130);
  run(90);
  save(app, "02-reply");
  app.screen = S_NURSERY;
  run(30);
  save(app, "03-nursery-mixed");
  h.s[0] = who("d", "Docs site", "Claude Haiku", SP_SPROUT, ST_STALLED);
  h.s[1] = who("e", "Review PR", "Copilot", SP_PUFF, ST_ERROR);
  h.s[2] = who("f", "Scratch notes", "Gemini", SP_TWINKLE, ST_THINKING);
  h.s[3] = who("g", "Tools", "pi", SP_PEBBLE, ST_TIDYING);
  h.s[4] = who("h", "Icon set", "Fable 5.2", SP_SPROUT, ST_DONE);
  h.n = 5, run(200);
  save(app, "04-nursery-states");
  for (int i = 0; i < 5; i++) h.s[i].state = ST_IDLE;
  run(500);
  save(app, "05-playtime");
  run(170);
  save(app, "06-playtime-later");
  app.nursery.callNext(app.pet);
  app.nursery.callNext(app.pet);
  run(12);
  save(app, "07-card");
  h.meter[0] = {true, 28, 55, -1, 140, 5000}, h.meter[1] = {true, 92, 49, -1, 95, 8000};
  h.meter[2] = {true, -1, -1, 42, 0, 0}, h.meter[3].shown = true, h.meter[4].shown = true;
  app.nursery.focus = -1;
  run(5);
  save(app, "07b-decorations");
  app.nursery.focus = MAX_SESSIONS;
  app.nursery.focusFor = 100;
  run(2);
  save(app, "07c-usage-card");
  app.nursery.focus = -1;
  app.screen = S_DESK;
  save(app, "08-desk");
  app.screen = S_HOP;
  save(app, "08-hop-ready");
  app.press();
  app.release(false);
  for (int i = 0; i < 200 && app.hop.state == Hop::RUN; i++) {
    app.now += 33;
    app.step();
    for (auto &t : app.hop.th)
      if (t.x > 62 && t.x < 62 + app.hop.speed * 5) app.press();
    if (app.hop.score >= 3 && app.hop.y > 30) break;
  }
  save(app, "09-hop");
  app.hop.release();
  for (int i = 0; i < 300 && app.hop.state != Hop::OVER; i++) app.now += 33, app.step();
  for (int i = 0; i < 20; i++) app.now += 33, app.step();
  save(app, "10-hop-over");
  app.screen = S_STACK;
  app.stk.press();
  for (int k = 0; k < 9; k++) {
    float target = app.stk.bx[app.stk.n - 1] + (k % 4 == 1 ? 9 : k % 4 == 2 ? -7 : 0);
    for (int i = 0; i < 300 && fabsf(app.stk.x - target) > 4.5f; i++) app.now += 33, app.step();
    if (k > 6) app.stk.x = target;
    app.press();
    for (int i = 0; i < 4; i++) app.now += 33, app.step();
  }
  for (int i = 0; i < 8; i++) app.now += 33, app.step();
  save(app, "11-stack");
  app.screen = S_FRAME;
  app.picAt = 0;
  app.pic = 0;
  save(app, "12-frame");
  app.screen = S_SETTINGS, app.switchedAt = 0;
  save(app, "13a-settings");
  app.release(true);
  for (int i = 0; i < 5; i++) app.release(true);
  save(app, "13b-settings-edit");
  app.menu.editing = false;
  app.screen = S_DESK;
  app.switchedAt = app.now;
  app.hold = 0;
  save(app, "13-toast");

  // every built-in theme, on the screens that show its colours
  app.now += 5000, app.switchedAt = 0, app.menu.editing = false;
  h.rx = app.now;
  h.s[0] = who("c", "Fix the login page", "GPT 6.3-astra", SP_BOLT, ST_REPLY);
  h.s[1] = who("a", "Build the parser", "Sonnet 5.6", SP_SPROUT, ST_WORKING);
  h.s[2] = who("b", "Write the docs", "Opus 5.6", SP_SPROUT, ST_DONE);
  h.n = 3;
  for (int i = 0; i < 90; i++) app.now += 33, h.rx = app.now, app.step();
  app.stk.state = Stack::RUN, app.hop.state = Hop::READY;
  for (int t = 0; t < THEME_COUNT; t++) {
    app.set.theme = t + 1, app.applyTheme();
    const int screens[] = {S_STATUS, S_NURSERY, S_HOP, S_STACK, S_SETTINGS, S_DESK};
    for (int k = 0; k < 6; k++) {
      app.screen = screens[k];
      char name[32];
      snprintf(name, sizeof name, "theme-%02d-%d", t, k);
      save(app, name);
    }
  }
}
