// Shared state, theme, particles and Nib, the original sprout creature.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <initializer_list>
#include "art_index.h"
#include "gfx.h"

struct Palette {
  Color bg, surface, fg, muted, accent, good, warn, bad, ink, night;
  bool dark = true;
  Color deep;  // the foot of a plain background
  // For scenes set at night, which stay dark under a light theme: text and stars turn pale.
  Palette atNight() const {
    Palette s = *this;
    if (!dark) {
      s.fg = mix(bg, 0xFFFF, 90), s.muted = mix(night, s.fg, 150);
      for (Color *c : {&s.accent, &s.good, &s.warn, &s.bad}) *c = mix(*c, 0xFFFF, 65);
    }
    return s;
  }
  // Eight theme colours: background, raised background, text, dim text, accent, red, green, yellow.
  void set(const uint32_t *c) {
    bg = hex(c[0]);
    fg = hex(c[2]);
    surface = mix(hex(c[1]), fg, 14);
    muted = mix(bg, fg, 160);
    accent = hex(c[4]);
    bad = hex(c[5]);
    good = readable(hex(c[6]));
    warn = readable(hex(c[7]));
    dark = luma(bg) < luma(fg);
    ink = dark ? mix(bg, 0, 60) : mix(fg, 0, 60);
    night = dark ? bg : mix(fg, 0, 40);
    deep = dark ? mix(bg, 0, 60) : mix(bg, surface, 160);
  }
  Color readable(Color c) const {
    for (int i = 0; i < 4 && abs(luma(c) - luma(bg)) < 110; i++) c = mix(c, fg, 70);
    return c;
  }
};

enum State { ST_REPLY, ST_LIMIT, ST_ERROR, ST_STALLED, ST_WORKING, ST_THINKING, ST_TIDYING, ST_DONE, ST_IDLE, ST_COUNT };
static const char *const STATE_KEYS[] = {"reply", "limit", "error", "stalled", "working", "thinking", "tidying", "done", "idle"};
static const char *const STATE_WORDS[] = {"Needs you", "Out of usage", "Error", "Stalled", "Working", "Thinking", "Tidying memory", "Done", "Idle"};
enum Species { SP_SPROUT, SP_BOLT, SP_PUFF, SP_TWINKLE, SP_PEBBLE };  // Claude, Codex, Copilot, Gemini, pi
static const char *const TOOL_KEYS[] = {"claude", "codex", "copilot", "gemini", "pi"};  // in Species order
static const int MAX_SESSIONS = 8;

struct Session {
  char id[14], name[28], model[16];
  uint8_t species, state, stage;
  int16_t usage;          // percent of the plan used, or -1
  uint16_t reset;         // minutes until it resets
  uint32_t age;
};
static inline uint32_t hashText(const char *s) {
  uint32_t h = 2166136261u;
  for (; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
  return h;
}
// The creature's colour says which model it is.
static inline Color modelColor(uint8_t species, const char *model) {
  if (species == SP_SPROUT) {
    if (strstr(model, "Opus")) return hex(0xa98bfa);
    if (strstr(model, "Haiku")) return hex(0x5fd0b4);
    if (strstr(model, "Fable")) return hex(0xf58fb4);
    return hex(0xfaa968);  // Sonnet and anything else
  }
  static const uint32_t shades[4][4] = {{0x4fc3d9, 0x7ddb8a, 0x6fa8ff, 0xd9d26a},    // Codex
                                        {0x8f9dff, 0xc58cff, 0x6fc0ff, 0xff9ad5},    // Copilot
                                        {0x6fb1ff, 0xf7b955, 0xb59cff, 0x66d9c2},    // Gemini
                                        {0xc9a27e, 0x9fbf8f, 0xd98c7a, 0xb0b7c9}};  // pi
  return hex(shades[species - 1][hashText(model) % 4]);
}
// How much of one tool's plan has been used: a short window and a long one, in percent, -1 if unknown.
struct Meter {
  bool shown = false;
  int16_t a = -1, b = -1, count = -1;
  uint16_t ar = 0, br = 0;  // minutes until each resets
};
static const int TOOLS = 5;
struct Host {
  Meter meter[TOOLS];
  const char *net = "";  // the board's Wi-Fi name, once it has one
  Session s[MAX_SESSIONS];
  int n = 0, cpu = 0, mem = 0, temp = 0, bat = -1;
  char song[64] = "", theme[24] = "retro-82";
  uint32_t epoch = 0, epochAt = 0, rx = 0;
};

static inline float frand() { return (rand() & 0x7FFF) / 32767.0f; }

struct Particle { float x, y, vx, vy, g, size; int life, max; Color c; uint8_t kind; };  // 0 dot, 1 heart, 2 confetti
struct Particles {
  static const int N = 40;
  Particle p[N] = {};
  void add(float x, float y, float vx, float vy, float g, float size, int life, Color c, uint8_t kind = 0) {
    for (auto &q : p)
      if (q.life <= 0) {
        q = {x, y, vx, vy, g, size, life, life, c, kind};
        return;
      }
  }
  void step() {
    for (auto &q : p)
      if (q.life > 0) q.x += q.vx, q.y += q.vy, q.vy += q.g, q.life--;
  }
  void clear() {
    for (auto &q : p) q.life = 0;
  }
  void draw(Canvas &cv) const;
};

static inline void heart(Canvas &cv, float x, float y, float s, Color c, int a = 255) {
  cv.circle(x - s * 0.5f, y, s * 0.6f, c, a);
  cv.circle(x + s * 0.5f, y, s * 0.6f, c, a);
  cv.triangle(x - s * 1.05f, y + s * 0.2f, x + s * 1.05f, y + s * 0.2f, x, y + s * 1.35f, c, a);
}
static inline void berry(Canvas &cv, float x, float y, float r, const Palette &p) {
  cv.line(x, y - r * 0.6f, x + r * 0.5f, y - r * 1.5f, 2.2f, p.good);
  cv.circle(x, y, r, p.bad);
  cv.circle(x - r * 0.35f, y - r * 0.35f, r * 0.28f, rgb(255, 255, 255), 200);
}
inline void Particles::draw(Canvas &cv) const {
  for (auto &q : p) {
    if (q.life <= 0) continue;
    int a = q.life * 3 > q.max ? 255 : 255 * q.life * 3 / q.max;
    if (q.kind == 1) heart(cv, q.x, q.y, q.size, q.c, a);
    else if (q.kind == 2) cv.line(q.x, q.y, q.x + q.vx * 2, q.y + 4, q.size, q.c, a);
    else cv.circle(q.x, q.y, q.size * (0.4f + 0.6f * q.life / q.max), q.c, a);
  }
}

enum Mood { M_HAPPY, M_IDLE, M_SLEEPY, M_BUSY, M_ALARM, M_HURT, M_THINK, M_DIZZY };
// The face for each State, in the order of that enum.
static const Mood STATE_MOODS[] = {M_ALARM, M_SLEEPY, M_HURT, M_DIZZY, M_BUSY, M_THINK, M_BUSY, M_HAPPY, M_IDLE};

struct NibLook {
  float x, y, r;  // feet position and body radius
  int stage;      // 0 egg, 1 sprout, 2 bud, 3 bloom
  Mood mood;
  uint32_t t;
  float squash = 0;    // +wide and flat, -tall and thin
  float crack = 0;     // egg only, 0..1
  float shadow = 1;    // 0 when in the air
  float run = -1;      // running phase, or -1
  uint8_t species = SP_SPROUT;
  Color tint = 0;      // 0: the theme's accent
  float look = 0;      // -1..1, turns the face left or right
};

static inline void drawFace(Canvas &cv, const Palette &p, const NibLook &n, float x, float cy, float rx, float ry, Color eye) {
  float r = n.r, ex = rx * 0.37f, ey = cy - ry * 0.1f, er = r * 0.17f;
  Color white = rgb(255, 250, 240);
  x += n.look * rx * 0.24f;  // the face slides across the body as it turns
  bool blink = (n.t + (uint32_t)(int)(n.x * 37)) % 3600 < 120;
  float look = n.mood == M_BUSY ? sinf(n.t / 300.0f) : n.look;
  float lw = r * 0.07f + 0.8f, up = n.mood == M_THINK ? -er * 0.5f : 0;
  for (int s = -1; s <= 1; s += 2) {
    float px = x + s * ex;
    if (n.mood == M_SLEEPY || blink) {
      cv.line(px - er, ey, px, ey + er * 0.35f, lw, eye);
      cv.line(px, ey + er * 0.35f, px + er, ey, lw, eye);
    } else if (n.mood == M_HAPPY) {
      cv.line(px - er, ey + er * 0.4f, px, ey - er * 0.45f, lw, eye);
      cv.line(px, ey - er * 0.45f, px + er, ey + er * 0.4f, lw, eye);
    } else if (n.mood == M_HURT) {
      cv.line(px - er * 0.7f, ey - er * 0.7f, px + er * 0.7f, ey + er * 0.7f, lw, eye);
      cv.line(px - er * 0.7f, ey + er * 0.7f, px + er * 0.7f, ey - er * 0.7f, lw, eye);
    } else if (n.mood == M_DIZZY) {  // heavy lids
      cv.line(px - er, ey - er * 0.2f, px + er, ey - er * 0.2f, lw, eye);
      cv.ellipse(px, ey + er * 0.3f, er * 0.5f, er * 0.4f, eye);
    } else {
      float big = n.mood == M_ALARM ? 1.15f : 1;
      cv.ellipse(px + look * er * 0.3f, ey + up, er * 0.82f * big, er * 1.08f * big, eye);
      cv.circle(px + look * er * 0.3f - er * 0.24f, ey - er * 0.42f + up, er * 0.32f, eye == p.ink ? white : p.ink);
    }
    cv.ellipse(x + s * rx * 0.62f, cy + ry * 0.14f, r * 0.13f, r * 0.08f, p.bad, 110);
  }
  float my = cy + ry * 0.17f, mw = r * 0.14f;
  if (n.mood == M_ALARM || n.mood == M_HURT) cv.ellipse(x, my + mw * 0.3f, mw * 0.6f, mw * 0.8f, eye);
  else if (n.mood == M_HAPPY) {
    cv.ellipse(x, my + mw * 0.15f, mw, mw * 0.85f, eye);
    cv.ellipse(x, my + mw * 0.55f, mw * 0.55f, mw * 0.35f, p.bad);
  } else if (n.mood == M_DIZZY || n.mood == M_THINK) {
    cv.line(x - mw * 0.6f, my + mw * 0.3f, x + mw * 0.6f, my + mw * 0.2f, lw * 0.8f, eye);
  } else {
    cv.line(x - mw * 0.7f, my, x, my + mw * 0.45f, lw * 0.8f, eye);
    cv.line(x, my + mw * 0.45f, x + mw * 0.7f, my, lw * 0.8f, eye);
  }
}

static inline void drawNib(Canvas &cv, const Palette &p, const NibLook &n) {
  float r = n.r, x = n.x;
  if (!cv.visible(n.y - r * 3.2f, n.y + r * 0.4f)) return;
  Color white = rgb(255, 250, 240), skin = n.tint ? n.tint : p.accent;
  float breathe = sinf(n.t / (n.mood == M_SLEEPY ? 700.0f : n.mood == M_BUSY ? 130.0f : 420.0f) + n.x) * 0.025f;
  float sq = n.squash + breathe;
  if (n.shadow > 0) cv.ellipse(x, n.y + r * 0.04f, r * 0.95f * n.shadow, r * 0.17f * n.shadow, 0, 80);

  if (n.stage == 0) {
    float wob = (n.mood == M_BUSY || n.mood == M_ALARM || n.mood == M_THINK) ? sinf(n.t / 70.0f) * r * 0.06f
                : (n.t % 3000 < 500 ? sinf(n.t / 60.0f) * r * 0.04f : 0);
    float rx = r * 0.74f * (1 + sq), ry = r * 0.96f * (1 - sq), cx = x + wob, cy = n.y - ry;
    Color shell = mix(white, skin, 30);
    cv.ellipse(cx, cy, rx, ry, mix(shell, p.ink, 45));
    cv.ellipse(cx - rx * 0.07f, cy - ry * 0.06f, rx * 0.91f, ry * 0.91f, shell);
    cv.circle(cx - rx * 0.38f, cy - ry * 0.32f, r * 0.13f, skin);
    cv.circle(cx + rx * 0.42f, cy + ry * 0.12f, r * 0.17f, skin);
    cv.circle(cx - rx * 0.22f, cy + ry * 0.55f, r * 0.09f, skin);
    cv.ellipse(cx - rx * 0.45f, cy - ry * 0.05f, rx * 0.09f, ry * 0.2f, rgb(255, 255, 255), 170);
    return;
  }

  Color body = skin, rim = mix(body, p.ink, 90), belly = mix(body, white, 110), leaf = p.good;
  float rx = r * (1 + sq), ry = r * 0.9f * (1 - sq), cy = n.y - ry - r * 0.06f;
  if (n.species == SP_PUFF) cy -= r * 0.18f + sinf(n.t / 260.0f + n.x) * r * 0.08f;  // it floats
  else
    for (int s = -1; s <= 1; s += 2) {
      float step = n.run >= 0 ? sinf(n.run + (s > 0 ? 3.14159f : 0)) : 0;
      cv.ellipse(x + s * r * 0.45f + step * r * 0.28f, n.y - r * 0.08f - fabsf(step) * r * 0.12f, r * 0.25f, r * 0.13f, rim);
    }
  float topY = cy - ry;

  switch (n.species) {
    case SP_BOLT: {  // a boxy helper with two antennae and a screen for a face
      for (int s = -1; s <= 1; s += 2) {
        float tx = x + s * rx * 0.75f, ty = topY - r * 0.3f + sinf(n.t / 300.0f + s) * r * 0.05f;
        cv.line(x + s * rx * 0.45f, topY + r * 0.15f, tx, ty, r * 0.1f + 1, rim);
        cv.circle(tx, ty, r * 0.14f, n.mood == M_ALARM ? p.bad : white);
      }
      cv.round(x - rx, topY, rx * 2, ry * 2, r * 0.48f, rim);
      cv.round(x - rx * 0.93f, topY + r * 0.02f, rx * 1.82f, ry * 1.84f, r * 0.45f, body);
      cv.round(x - rx * 0.72f + n.look * rx * 0.16f, cy - ry * 0.55f, rx * 1.44f, ry * 1.08f, r * 0.28f, mix(p.ink, body, 25));
      NibLook f = n;
      f.r = r * 0.95f;
      drawFace(cv, p, f, x, cy, rx, ry, mix(body, white, 170));
      return;
    }
    case SP_PUFF: {  // a little cloud with wings
      float flap = sinf(n.t / (n.mood == M_BUSY ? 60.0f : 180.0f)) * r * 0.22f;
      for (int s = -1; s <= 1; s += 2) cv.triangle(x + s * rx * 0.7f, cy, x + s * rx * 1.55f, cy - r * 0.35f + flap, x + s * rx * 0.9f, cy + r * 0.45f, belly);
      const float lump[4][3] = {{-0.62f, 0.12f, 0.52f}, {0.62f, 0.12f, 0.52f}, {-0.25f, -0.42f, 0.55f}, {0.34f, -0.34f, 0.48f}};
      for (auto &l : lump) cv.circle(x + l[0] * rx, cy + l[1] * ry, l[2] * r + 1.2f, rim);
      cv.ellipse(x, cy + ry * 0.14f, rx * 0.95f + 1.2f, ry * 0.78f + 1.2f, rim);
      for (auto &l : lump) cv.circle(x + l[0] * rx, cy + l[1] * ry, l[2] * r, body);
      cv.ellipse(x, cy + ry * 0.14f, rx * 0.95f, ry * 0.78f, body);
      break;
    }
    case SP_TWINKLE: {  // two star tufts in two colours
      Color other = mix(body, hex(0xff8fc8), 150);
      for (int s = -1; s <= 1; s += 2) {
        Color c = s < 0 ? body : other;
        cv.triangle(x + s * rx * 0.95f, cy - ry * 0.15f, x + s * rx * 0.85f, topY - r * 0.42f, x + s * rx * 0.1f, topY + r * 0.2f, c);
      }
      cv.ellipse(x, cy, rx, ry, rim);
      cv.ellipse(x - rx * 0.03f, cy - ry * 0.05f, rx * 0.93f, ry * 0.91f, body);
      float sy = topY - r * 0.2f, k = r * (0.2f + 0.04f * sinf(n.t / 200.0f));
      cv.triangle(x - k, sy, x + k, sy, x, sy - k * 1.6f, white);
      cv.triangle(x - k, sy, x + k, sy, x, sy + k * 1.6f, white);
      break;
    }
    case SP_PEBBLE: {  // a round stone under a mushroom cap
      cv.ellipse(x, cy, rx, ry, rim);
      cv.ellipse(x - rx * 0.03f, cy - ry * 0.05f, rx * 0.93f, ry * 0.91f, mix(body, white, 70));
      cv.ellipse(x, topY + r * 0.12f, rx * 1.08f, r * 0.46f, mix(body, p.ink, 60));
      cv.ellipse(x, topY + r * 0.05f, rx * 0.98f, r * 0.38f, body);
      cv.circle(x - rx * 0.45f, topY, r * 0.11f, white);
      cv.circle(x + rx * 0.3f, topY - r * 0.12f, r * 0.14f, white);
      break;
    }
    default: {  // Sprout: stem, leaves, then a flower
      float sway = sinf(n.t / 600.0f + n.x) * r * 0.09f - (n.run >= 0 ? r * 0.18f : 0) - n.look * r * 0.12f;
      float tipX = x + sway, tipY = topY - r * 0.42f;
      cv.line(x, topY + r * 0.1f, tipX, tipY, r * 0.11f + 1, mix(leaf, p.ink, 40));
      auto leafAt = [&](float dir, float len) {
        for (int i = 0; i <= 5; i++) {
          float k = i / 5.0f;
          cv.circle(tipX + dir * len * k, tipY - sinf(k * 1.7f) * len * 0.45f, r * 0.13f * sinf(0.35f + k * 2.6f) + 0.8f, leaf);
        }
      };
      leafAt(1, r * 0.52f);
      if (n.stage >= 2) leafAt(-1, r * 0.44f);
      if (n.stage >= 3) {
        for (int i = 0; i < 5; i++) {
          float a = i * 1.2566f + n.t / 2000.0f;
          cv.circle(tipX + cosf(a) * r * 0.17f, tipY - r * 0.12f + sinf(a) * r * 0.17f, r * 0.13f, white);
        }
        cv.circle(tipX, tipY - r * 0.12f, r * 0.1f, p.warn);
      }
      cv.ellipse(x, cy, rx, ry, rim);
      cv.ellipse(x - rx * 0.03f, cy - ry * 0.05f, rx * 0.93f, ry * 0.91f, body);
    }
  }
  cv.ellipse(x + n.look * rx * 0.15f, cy + ry * 0.42f, rx * 0.56f, ry * 0.4f, belly, 200);
  cv.ellipse(x - rx * 0.48f, cy - ry * 0.45f, rx * 0.16f, ry * 0.1f, white, 140);
  if (n.species == SP_SPROUT && n.stage >= 1 && n.mood == M_DIZZY) cv.circle(x + rx * 0.75f, cy - ry * 0.4f, r * 0.12f, hex(0x8fd0ff));
  drawFace(cv, p, n, x, cy, rx, ry, p.ink);
}

// What is shared by all the creatures: the berries you have to hand out.
struct Pet {
  uint16_t crumbs = 3;
};
