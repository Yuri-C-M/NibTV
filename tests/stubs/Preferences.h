#pragma once
#include "Arduino.h"
struct Preferences { String getString(const char *, const char *) { return "net"; } size_t getBytes(const char *, void *p, size_t n) { memset(p, 7, n); return n; } };
