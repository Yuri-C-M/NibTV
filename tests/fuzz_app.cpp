// Random state, input and time (including the 49-day wrap), every band drawn. Run by tools/check.sh.
#include <stdio.h>
#include <vector>
#include "app.h"
int main() {
  static std::vector<Color> art(ART_COUNT * 57600);
  static Color band[240 * 40];
  for (int seed = 1; seed <= 12; seed++) {
    srand(seed);
    App *a = new App;
    a->art = art.data();
    a->now = seed % 3 == 0 ? 0xFFFFF000u : rand();
    for (int it = 0; it < 1500; it++) {
      Host &h = a->host;
      if (rand() % 20 == 0) {
        h.n = rand() % 9;
        for (int i = 0; i < 8; i++) {
          Session &q = h.s[i];
          snprintf(q.id, sizeof q.id, "id%d", rand() % 12);
          int L = rand() % 27; for (int k = 0; k < L; k++) q.name[k] = 1 + rand() % 255; q.name[L] = 0;
          snprintf(q.model, sizeof q.model, "%s", rand() % 2 ? "Opus 5" : "x");
          q.species = rand() % 5; q.state = rand() % ST_COUNT; q.stage = rand() % 4; q.usage = rand(); q.reset = rand(); q.age = rand();
        }
        for (auto &m : h.meter) m.shown = rand() % 2, m.a = rand(), m.b = rand() % 2 ? -1 : rand() % 300 - 100, m.count = rand(), m.ar = rand(), m.br = rand();
        h.cpu = rand() - RAND_MAX / 2; h.mem = rand(); h.temp = rand() - 1000; h.bat = rand() - 5;
        int L = rand() % 63; for (int k = 0; k < L; k++) h.song[k] = 1 + rand() % 255; h.song[L] = 0;
        h.epoch = (uint32_t)rand() * 2u; h.epochAt = a->now - rand() % 100000; h.rx = rand() % 5 ? a->now : 0;
      }
      switch (rand() % 14) {
        case 0: a->press(); a->release(true); break;
        case 1: a->longPress(); break;
        case 2: a->press(); break;
        case 3: a->release(rand() % 2); break;
        case 4: a->set.theme = rand() % (THEME_COUNT + 1); a->applyTheme(); break;
        case 5: a->screen = rand() % S_COUNT; break;
        case 6: a->showAlert(); break;
      }
      a->now += rand() % 7 ? 33 : rand() % 30000;
      a->step();
      a->hold = rand() % 10 ? 0 : (rand() % 100) / 100.0f;
      if (rand() % 6 == 0) {
        Canvas cv; cv.px = band;
        for (cv.top = 0; cv.top < 240; cv.top += cv.rows) a->draw(cv);
      }
    }
    delete a;
  }
  puts("app fuzz: survived");
}
