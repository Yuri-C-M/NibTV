#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <deque>
#include <memory>
inline uint32_t fake_ms;
inline uint32_t millis() { return fake_ms; }
inline void esp_fill_random(void *p, int n) { for (int i = 0; i < n; i++) ((uint8_t *)p)[i] = rand(); }
struct String : std::string { using std::string::string; String() {} String(const std::string &s) : std::string(s) {} };
struct EspClass { uint64_t getEfuseMac() { return 0x1234567890abULL; } };
inline EspClass ESP;
