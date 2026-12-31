// Updates over Wi-Fi. The computer connects over TCP; the board answers with 8 random
// bytes, and every message after that is AES-256-GCM sealed with the key shared at setup:
//   2 bytes length | 12 bytes IV | ciphertext | 16 bytes tag
// The random bytes and a message counter are authenticated with each message, so nothing
// recorded earlier can be played back. Each accepted message is answered with one byte.
#pragma once
#include <Arduino.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <mbedtls/gcm.h>

struct WifiLink {
  static const int PORT = 4747, MAX = 4096;
  struct Peer {
    WiFiClient sock;
    uint8_t challenge[8];
    uint32_t count = 0, heard = 0;
    int have = 0;
  };
  WiFiServer server{PORT, 2};
  Peer peers[2];  // 0: the computer in use. 1: a newcomer, until it proves it has the key.
  uint8_t key[32];
  uint8_t *in[2] = {nullptr, nullptr};
  char name[16] = "";
  bool configured = false, serving = false;

  static bool unhex(const char *s, uint8_t *out, size_t n) {
    if (!s || strlen(s) != n * 2) return false;
    for (size_t i = 0; i < n; i++) {
      char pair[3] = {s[2 * i], s[2 * i + 1], 0}, *end;
      out[i] = strtoul(pair, &end, 16);
      if (*end) return false;
    }
    return true;
  }
  void begin(Preferences &prefs) {
    String ssid = prefs.getString("ssid", "");
    configured = ssid.length() && prefs.getBytes("key", key, 32) == 32;
    if (!configured) return;
    for (auto &b : in)
      if (!b && !(b = (uint8_t *)malloc(MAX + 1))) configured = false;
    if (!configured) return;
    uint64_t mac = ESP.getEfuseMac();
    snprintf(name, sizeof name, "nib-%02x%02x", (unsigned)(mac >> 32) & 255, (unsigned)(mac >> 40) & 255);
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(name);
    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid.c_str(), prefs.getString("pass", "").c_str());
  }
  bool up() const { return configured && WiFi.status() == WL_CONNECTED; }

  // Opens one sealed message in place. body is IV, ciphertext and tag.
  bool open(const uint8_t *body, int len, const uint8_t *challenge, uint32_t count, uint8_t *out) {
    if (len < 12 + 16) return false;
    uint8_t aad[12];
    memcpy(aad, challenge, 8);
    for (int i = 0; i < 4; i++) aad[8 + i] = count >> (24 - 8 * i);
    mbedtls_gcm_context g;
    mbedtls_gcm_init(&g);
    int n = len - 28;
    bool ok = !mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256) &&
              !mbedtls_gcm_auth_decrypt(&g, n, body, 12, aad, sizeof aad, body + 12 + n, 16, body + 12, out);
    mbedtls_gcm_free(&g);
    if (ok) out[n] = 0;
    return ok;
  }

  // Never blocks. Calls onMessage with each message that opens correctly.
  void poll(void (*onMessage)(const char *)) {
    if (!up()) {
      serving = false;
      return;
    }
    if (!serving) {
      server.begin();
      MDNS.end();
      MDNS.begin(name);
      serving = true;
    }
    if (WiFiClient fresh = server.available()) {
      int slot = peers[0].sock.connected() ? 1 : 0;
      peers[slot].sock.stop();
      peers[slot] = Peer();
      peers[slot].sock = fresh;
      peers[slot].heard = millis();
      esp_fill_random(peers[slot].challenge, 8);
      peers[slot].sock.write(peers[slot].challenge, 8);
    }
    static uint8_t plain[MAX + 1];
    for (int i = 0; i < 2; i++) {
      Peer &p = peers[i];
      if (!p.sock.connected()) continue;
      if (millis() - p.heard > (i ? 5000u : 15000u)) {
        p.sock.stop();
        continue;
      }
      while (p.sock.available()) {
        int want = p.have < 2 ? 2 : 2 + (in[i][0] << 8 | in[i][1]);
        if (want > MAX) {
          p.sock.stop();
          break;
        }
        int got = p.sock.read(in[i] + p.have, want - p.have);
        if (got <= 0) break;
        p.have += got;
        if (p.have < 2 || p.have < 2 + (in[i][0] << 8 | in[i][1])) continue;
        if (!open(in[i] + 2, p.have - 2, p.challenge, p.count, plain)) {
          p.sock.stop();
          break;
        }
        p.count++;
        p.have = 0;
        p.heard = millis();
        p.sock.write((uint8_t)1);
        onMessage((const char *)plain);
        if (i == 1) {  // it has the key: it takes over
          peers[0].sock.stop();
          peers[0] = peers[1];
          peers[1] = Peer();
          uint8_t *t = in[0];
          in[0] = in[1], in[1] = t;
          break;
        }
      }
    }
  }
};
