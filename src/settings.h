// What can be changed from the board itself, and the screen that changes it.
// One touch pad: a tap starts editing, then taps move down and a hold changes the value.
#pragma once
#include "themes.h"

struct Settings {
  uint8_t brightness = 2;  // index into LEVELS
  uint8_t night = 1;       // dim from 22:00 to 07:00
  uint8_t flash = 1;       // flash the backlight when a session needs you
  uint8_t slide = 1;       // index into SLIDE_SECONDS
  uint8_t screens = 0x3F;  // one bit per screen that is shown, settings excluded
  uint8_t sleep = 1;       // dim right down when the computer has been gone a while
  uint8_t theme = 0;       // 0 follows the computer, otherwise THEMES[theme - 1]
  // New settings go at the end, so that saved ones still load.

  // Makes whatever was read from storage safe to use.
  void check() {
    brightness %= 4, night %= 2, flash %= 2, slide %= 4, sleep %= 2;
    theme %= THEME_COUNT + 1;
    screens &= 0x3F;
    if (!screens) screens = 0x3F;
  }
  // The backlight level, 0..255. hour is -1 when the time is not known.
  uint8_t level(int hour) const {
    static const uint8_t LEVELS[] = {45, 110, 200, 255};
    bool dark = night && hour >= 0 && (hour >= 22 || hour < 7);
    return dark && LEVELS[brightness] > 25 ? 25 : LEVELS[brightness];
  }
  uint32_t slideMs() const {
    static const uint16_t SLIDE_SECONDS[] = {10, 20, 60, 300};
    return SLIDE_SECONDS[slide] * 1000u;
  }
};

struct Menu {
  static const int SCREENS = 6, ROWS = 6 + SCREENS + 1, VISIBLE = 5;
  bool editing = false;
  int row = 0;
  uint32_t touched = 0;

  void open(uint32_t now) { editing = true, row = 0, touched = now; }
  void down(uint32_t now) { row = (row + 1) % ROWS, touched = now; }
  // A hold while editing. Returns false when it was on "Done".
  bool change(Settings &s, uint32_t now) {
    touched = now;
    switch (row) {
      case 0: s.theme = (s.theme + 1) % (THEME_COUNT + 1); break;
      case 1: s.brightness = (s.brightness + 1) % 4; break;
      case 2: s.night ^= 1; break;
      case 3: s.flash ^= 1; break;
      case 4: s.slide = (s.slide + 1) % 4; break;
      case 5: s.sleep ^= 1; break;
      case ROWS - 1: editing = false; return false;
      default: {
        uint8_t next = s.screens ^ (1 << (row - 6));
        if (next) s.screens = next;  // one screen always stays
      }
    }
    return true;
  }
  void draw(Canvas &cv, const Palette &p, const Settings &s, const char *const *names, const char *net) const {
    cv.gradient(0, 240, p.bg, p.deep);
    cv.center(F_BODY, "Settings", 120, 12, p.fg);
    static const char *const bright[] = {"Low", "Medium", "High", "Max"};
    static const char *const slides[] = {"10 s", "20 s", "1 min", "5 min"};
    int first = editing ? row - 2 : 0;
    if (first > ROWS - VISIBLE) first = ROWS - VISIBLE;
    if (first < 0) first = 0;
    for (int k = 0; k < VISIBLE; k++) {
      int i = first + k, y = 36 + k * 32;
      bool on = editing && i == row;
      cv.round(10, y, 212, 28, 14, on ? mix(p.surface, p.accent, 90) : p.surface);
      char label[24];
      const char *value = "";
      bool toggle = false, set = false;
      if (i == 0) snprintf(label, sizeof label, "Theme"), value = s.theme ? THEMES[s.theme - 1].name : "Computer";
      else if (i == 1) snprintf(label, sizeof label, "Brightness"), value = bright[s.brightness];
      else if (i == 2) snprintf(label, sizeof label, "Night dimming"), toggle = true, set = s.night;
      else if (i == 3) snprintf(label, sizeof label, "Alert flash"), toggle = true, set = s.flash;
      else if (i == 4) snprintf(label, sizeof label, "Slideshow"), value = slides[s.slide];
      else if (i == 5) snprintf(label, sizeof label, "Sleep when away"), toggle = true, set = s.sleep;
      else if (i == ROWS - 1) snprintf(label, sizeof label, "Done");
      else snprintf(label, sizeof label, "Show %s", names[i - 6]), toggle = true, set = s.screens >> (i - 6) & 1;
      cv.text(F_CAPTION, label, 24, y + 9, p.fg);
      if (toggle) {  // a switch
        cv.round(178, y + 6, 32, 16, 8, set ? p.good : mix(p.bg, p.fg, 60));
        cv.circle(set ? 202 : 186, y + 14, 6, rgb(255, 255, 255));
      } else {
        cv.right(F_CAPTION, value, 210, y + 9, p.accent);
      }
    }
    // where the list is scrolled to
    cv.round(229, 36, 4, 156, 2, p.surface);
    cv.round(229, 36 + first * 156.0f / ROWS, 4, VISIBLE * 156.0f / ROWS, 2, p.muted);
    cv.center(F_CAPTION, editing ? "Tap: next   Hold: change" : "Tap to edit", 120, 204, p.muted);
    if (net[0]) cv.center(F_CAPTION, net, 120, 222, p.muted);
  }
};
