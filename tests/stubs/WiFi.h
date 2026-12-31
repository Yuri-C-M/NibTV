#pragma once
#include "Arduino.h"
struct Pipe { std::deque<uint8_t> in; bool open = true; int acks = 0; };
struct WiFiClient {
  std::shared_ptr<Pipe> p;
  explicit operator bool() const { return (bool)p; }
  bool connected() { return p && p->open; }
  void stop() { if (p) p->open = false; p.reset(); }
  int available() { return p ? p->in.size() : 0; }
  int read(uint8_t *to, int n) { int k = 0; int chunk = 1 + rand() % 700; while (k < n && k < chunk && p && !p->in.empty()) to[k++] = p->in.front(), p->in.pop_front(); return k; }
  void write(uint8_t) { if (p) p->acks++; }
  void write(const uint8_t *, int) {}
};
inline std::deque<WiFiClient> arriving;
struct WiFiServer { WiFiServer(int, int) {} void begin() {} WiFiClient available() { WiFiClient c; if (!arriving.empty()) c = arriving.front(), arriving.pop_front(); return c; } };
enum { WL_CONNECTED = 3, WIFI_STA = 1 };
struct WiFiClass { void persistent(bool) {} void mode(int) {} void setHostname(const char *) {} void setAutoReconnect(bool) {} void begin(const char *, const char *) {} int status() { return WL_CONNECTED; } };
inline WiFiClass WiFi;
