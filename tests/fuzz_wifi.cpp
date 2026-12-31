// Attacks the Wi-Fi code with a stand-in radio and cipher (tests/stubs). Run by tools/check.sh.
#include "wifi_link.h"
#include <assert.h>
static int got;
static void onMessage(const char *m) { got++; assert(strlen(m) <= WifiLink::MAX); }
static std::string frame(int n, bool good) {  // length, iv, body, tag
  std::string f; int len = 12 + n + 16; f += char(len >> 8), f += char(len);
  f += std::string(12, 'i') + std::string(n, 'm') + std::string(16, good ? 'T' : 'x'); return f;
}
int main() {
  for (int seed = 1; seed <= 300; seed++) {
    srand(seed);
    WifiLink *w = new WifiLink;
    Preferences prefs; w->begin(prefs);
    std::shared_ptr<Pipe> pipes[6];
    for (int it = 0; it < 400; it++) {
      int who = rand() % 6;
      switch (rand() % 6) {
        case 0: pipes[who] = std::make_shared<Pipe>(); arriving.push_back(WiFiClient{pipes[who]}); break;
        case 1: if (pipes[who]) { std::string f = frame(rand() % 3 ? rand() % 100 : rand() % 5000, rand() % 2); for (char c : f) pipes[who]->in.push_back(c); } break;
        case 2: if (pipes[who]) for (int k = rand() % 60; k; k--) pipes[who]->in.push_back(rand()); break;
        case 3: if (pipes[who]) pipes[who]->open = rand() % 4; break;
        case 4: fake_ms += rand() % 8000; break;
      }
      w->poll(onMessage);
    }
    for (auto &b : w->in) free(b);
    delete w; arriving.clear();
  }
  // a stranger holding the line open must not stop the real computer
  WifiLink *w = new WifiLink; Preferences prefs; w->begin(prefs); got = 0;
  auto bad = std::make_shared<Pipe>(), good = std::make_shared<Pipe>();
  arriving.push_back(WiFiClient{bad}); w->poll(onMessage);
  arriving.push_back(WiFiClient{good}); w->poll(onMessage);
  for (char c : frame(10, true)) good->in.push_back(c);
  for (int i = 0; i < 40; i++) w->poll(onMessage);
  assert(got == 1 && good->acks == 1 && !bad->open);
  puts("wifi fuzz: survived");
}
