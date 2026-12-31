// Reads update lines and prints what the board would make of each. Driven by test_host.py;
// with --fuzz it damages the lines it is given, many times over, and must not crash.
#include <stdio.h>
#include <string>
#include <vector>
#ifndef constrain
#define constrain(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#endif
#include "update.h"

int main(int argc, char **) {
  static Host h;
  static Palette pal;
  std::vector<std::string> lines;
  for (std::string line; ;) {
    int c = getchar();
    if (c == '\n' || c == EOF) {
      if (!line.empty()) lines.push_back(line);
      line.clear();
      if (c == EOF) break;
    } else {
      line += (char)c;
    }
  }
  if (argc > 1) {  // --fuzz
    srand(1);
    for (int round = 0; round < 20000; round++) {
      std::string s = lines[rand() % lines.size()];
      for (int k = 1 + rand() % 6; k; k--) {
        size_t at = s.empty() ? 0 : rand() % s.size();
        switch (rand() % 4) {
          case 0: s.insert(at, 1, "{}[]\",:-0123456789e."[rand() % 20]); break;
          case 1: if (!s.empty()) s.erase(at, 1 + rand() % 9); break;
          case 2: if (!s.empty()) s[at] = 1 + rand() % 255; break;
          default: s.insert(at, s.substr(at, rand() % 200));
        }
      }
      applyUpdate(s.c_str(), h, pal, round);
    }
    puts("survived");
    return 0;
  }
  for (auto &line : lines) {
    if (!applyUpdate(line.c_str(), h, pal, 1)) {
      puts("ignored");
      continue;
    }
    printf("cpu=%d bat=%d song=%s n=%d", h.cpu, h.bat, h.song, h.n);
    for (int i = 0; i < h.n; i++)
      printf(" [%s %s %s %d %s %d %d]", h.s[i].id, h.s[i].name, h.s[i].model, h.s[i].species, STATE_KEYS[h.s[i].state],
             h.s[i].stage, (int)h.s[i].usage);
    for (int i = 0; i < TOOLS; i++)
      if (h.meter[i].shown) printf(" {%s %d %d %d}", TOOL_KEYS[i], (int)h.meter[i].a, (int)h.meter[i].b, (int)h.meter[i].count);
    puts("");
  }
}
