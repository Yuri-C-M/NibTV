// The nursery: a 2.5D room where each open session is a creature.
// A creature has a place on the floor (x -1..1, depth z 0 back..1 front); the screen
// position, size and drawing order all follow from that.
#pragma once
#include <initializer_list>
#include "nib.h"

static inline Color stateColor(const Palette &p, int st) {
  switch (st) {
    case ST_REPLY: case ST_ERROR: return p.bad;
    case ST_LIMIT: case ST_STALLED: return p.warn;
    case ST_WORKING: case ST_THINKING: case ST_TIDYING: return p.accent;
    case ST_DONE: return p.good;
    default: return p.muted;
  }
}
static inline const char *petName(const char *id) {
  static const char *const n[] = {"Pip", "Momo", "Tofu", "Bean", "Miso", "Pico", "Nori", "Kiwi", "Olive", "Puck", "Fig", "Bun", "Yuzu", "Dot", "Sol", "Juno"};
  return n[hashText(id) % 16];
}
static inline const char *toolName(int species) {
  static const char *const n[] = {"Claude Code", "Codex", "Copilot", "Antigravity", "pi"};
  return n[species];
}
static inline void ageText(char *b, size_t n, uint32_t s) {
  if (s < 100) snprintf(b, n, "%us", (unsigned)s);
  else if (s < 6000) snprintf(b, n, "%um", (unsigned)(s / 60));
  else snprintf(b, n, "%uh", (unsigned)(s / 3600));
}

struct Critter {
  enum Act { WANDER, REST, BALL, CHAT, BLOCKS, FOLLOW };
  char id[14] = "";
  float x = 0, z = 0.5f, tx = 0, tz = 0.5f, hop = 0, hopV = 0, look = 0;
  int act = WANDER, timer = 0, mate = -1, fed = 0;
  bool used = false, moving = false;
};

struct Nursery {
  Critter c[MAX_SESSIONS];
  Session s[MAX_SESSIONS];
  Meter meter[TOOLS];
  int n = 0, focus = -1, focusFor = 0, clock = 0, blocks = 1;
  float ballX = 0.35f, ballZ = 0.7f, ballVX = 0, ballVZ = 0, ballY = 0, ballVY = 0, spin = 0;
  Particles fx;

  static float screenX(float x, float z) { return 120 + x * (92 + z * 20); }
  static float screenY(float z) { return 118 + z * 100; }
  static float scale(float z) { return 0.68f + z * 0.45f; }

  // Matches the new list to the creatures already in the room, so nobody teleports.
  void sync(const Session *list, int count) {
    Critter next[MAX_SESSIONS];
    for (int i = 0; i < count; i++) {
      int found = -1;
      for (int k = 0; k < MAX_SESSIONS; k++)
        if (c[k].used && !strcmp(c[k].id, list[i].id)) found = k;
      if (found >= 0) next[i] = c[found];
      else {  // a newcomer walks in from the side
        next[i] = Critter();
        snprintf(next[i].id, sizeof next[i].id, "%s", list[i].id);
        next[i].used = true;
        next[i].x = (i & 1) ? 1.25f : -1.25f;
        next[i].z = next[i].tz = 0.35f + frand() * 0.5f;
        next[i].tx = frand() - 0.5f;
        next[i].timer = 90;
      }
    }
    const char *watched = focus >= 0 && focus < n ? c[focus].id : "";
    int keep = -1;
    for (int i = 0; i < count; i++)
      if (!strcmp(watched, next[i].id)) keep = i;
    for (int i = 0; i < MAX_SESSIONS; i++) {
      c[i] = i < count ? next[i] : Critter();
      c[i].mate = -1;
      if (i < count) {
        if (i < n && s[i].state != list[i].state && !strcmp(s[i].id, list[i].id) && list[i].state == ST_DONE) c[i].hopV = 5;
        s[i] = list[i];
      }
    }
    n = count;
    if (focus < MAX_SESSIONS) focus = keep;
  }

  // Each tap calls the next creature forward, and after the last one reads out the decorations.
  void callNext(Pet &pet) {
    int next = focus;
    for (int tries = 0; tries <= MAX_SESSIONS + TOOLS; tries++) {
      next = (next + 1) % (MAX_SESSIONS + TOOLS);
      if (next < MAX_SESSIONS ? next < n : meter[next - MAX_SESSIONS].shown) break;
    }
    if (next < MAX_SESSIONS ? next >= n : !meter[next - MAX_SESSIONS].shown) return;
    focus = next;
    focusFor = 180;
    if (focus >= MAX_SESSIONS) return;
    if (pet.crumbs && s[focus].state != ST_LIMIT) {
      pet.crumbs--;
      c[focus].fed = 20;
    } else {
      c[focus].hopV = 4;
    }
  }

  void kick(float fromX) {
    ballVX = (ballX - fromX > 0 ? 1 : -1) * (0.012f + frand() * 0.018f);
    ballVZ = (frand() - 0.5f) * 0.03f;
    ballVY = 3 + frand() * 3;
  }

  // Of a few random places, the one with the most room around it.
  void openSpot(int i, int skip, float &x, float &z) const {
    float best = -1;
    for (int k = 0; k < 8; k++) {
      float px = frand() * 1.7f - 0.85f, pz = 0.08f + frand() * 0.9f, near = 9;
      for (int j = 0; j < n; j++) {
        if (j == i || j == skip) continue;
        float dx = px - c[j].tx, dz = (pz - c[j].tz) * 1.4f;
        near = fminf(near, dx * dx + dz * dz);
      }
      if (near > best) best = near, x = px, z = pz;
    }
  }

  void think(int i) {  // what an idle creature does next
    Critter &a = c[i];
    a.mate = -1;
    a.timer = 90 + rand() % 150;
    int others[MAX_SESSIONS], k = 0;
    for (int j = 0; j < n; j++)
      if (j != i && (s[j].state == ST_IDLE || s[j].state == ST_DONE) && c[j].mate < 0) others[k++] = j;
    int roll = rand() % 100;
    if (k && roll < 30) {  // go and talk to a friend
      int j = others[rand() % k];
      float mid = 0, mz = 0.5f;
      openSpot(i, j, mid, mz);
      mid = mid < -0.6f ? -0.6f : mid > 0.6f ? 0.6f : mid;
      a.act = c[j].act = Critter::CHAT;
      a.mate = j, c[j].mate = i;
      a.tx = mid - 0.24f, c[j].tx = mid + 0.24f, a.tz = c[j].tz = mz;
      a.timer = c[j].timer = 220;
    } else if (k && roll < 42) {
      a.act = Critter::FOLLOW, a.mate = others[rand() % k];
    } else if (roll < 62) {
      a.act = Critter::BALL;
    } else if (roll < 74) {
      bool taken = false;
      for (int j = 0; j < n; j++) taken |= j != i && c[j].act == Critter::BLOCKS && s[j].state == ST_IDLE;
      a.act = taken ? Critter::WANDER : Critter::BLOCKS;  // one builder at a time
      if (taken) openSpot(i, -1, a.tx, a.tz);
      else a.tx = -0.6f, a.tz = 0.82f;
    } else if (roll < 86) {
      a.act = Critter::REST, a.tx = a.x, a.tz = a.z;
    } else {
      a.act = Critter::WANDER;
      openSpot(i, -1, a.tx, a.tz);
    }
  }

  void step() {
    clock++;
    fx.step();
    if (focusFor && !--focusFor) focus = -1;
    // the ball rolls, bounces and stays in the room
    ballX += ballVX, ballZ += ballVZ, spin += ballVX * 9;
    ballVX *= 0.97f, ballVZ *= 0.95f;
    ballVY -= 0.6f, ballY += ballVY;
    if (ballY < 0) ballY = 0, ballVY = ballVY < -1.5f ? -ballVY * 0.55f : 0;
    if (fabsf(ballX) > 0.9f) ballX = ballX > 0 ? 0.9f : -0.9f, ballVX = -ballVX;
    if (ballZ < 0.15f || ballZ > 0.98f) ballZ = ballZ < 0.15f ? 0.15f : 0.98f, ballVZ = -ballVZ;

    int waiting = 0, desks = 0, beds = 0;
    for (int i = 0; i < n; i++) {
      Critter &a = c[i];
      int st = s[i].state;
      float speed = 0.011f;
      if (a.timer) a.timer--;
      if (a.fed && !--a.fed) {
        a.hopV = 5;
        fx.add(screenX(a.x, a.z), screenY(a.z) - 44, -0.6f, -1.4f, 0.02f, 4, 30, 0xFA8A, 1);
        fx.add(screenX(a.x, a.z) + 8, screenY(a.z) - 38, 0.7f, -1.2f, 0.02f, 3, 30, 0xFA8A, 1);
      }
      if (st == ST_REPLY) {  // comes to the front and waves you down
        a.tx = (waiting % 2 ? -1 : 1) * 0.3f * ((waiting + 1) / 2), a.tz = 0.93f;
        waiting++, speed = 0.028f;
        if (a.hop <= 0 && clock % 24 == 0) a.hopV = 4.5f;
      } else if (st == ST_WORKING || st == ST_THINKING || st == ST_TIDYING) {  // its own spot along the back
        static const float dx[] = {-0.55f, 0.1f, 0.68f, -0.2f, 0.42f, -0.8f, 0.85f, -0.4f}, dz[] = {0.22f, 0.12f, 0.3f, 0.52f, 0.55f, 0.6f, 0.68f, 0.1f};
        a.tx = dx[desks % 8], a.tz = dz[desks % 8];
        desks++, speed = 0.02f;
      } else if (st == ST_LIMIT) {  // to bed, front right
        a.tx = 0.74f - beds * 0.36f, a.tz = 0.8f;
        beds++;
      } else if (st == ST_STALLED || st == ST_ERROR) {
        a.tx = a.x, a.tz = a.z;
      } else {
        if (!a.timer) think(i);
        if (a.act == Critter::BALL) {
          a.tx = ballX - (ballX > a.x ? 0.1f : -0.1f), a.tz = ballZ;
          speed = 0.016f;
          if (fabsf(a.x - ballX) < 0.14f && fabsf(a.z - ballZ) < 0.1f && ballY < 6 && fabsf(ballVX) < 0.01f) kick(a.x), a.hopV = 3;
        } else if (a.act == Critter::FOLLOW && a.mate >= 0 && a.mate < n) {
          a.tx = c[a.mate].x + (a.x < c[a.mate].x ? -0.45f : 0.45f), a.tz = c[a.mate].z;
        } else if (a.act == Critter::BLOCKS && fabsf(a.x - a.tx) < 0.03f && clock % 40 == 0) {
          a.hopV = 3;
          blocks = blocks >= 5 ? 0 : blocks + 1;
        }
        if (st == ST_DONE && a.hop <= 0 && (clock + i * 17) % 75 == 0) {
          a.hopV = 4;
          for (int k = 0; k < 5; k++)
            fx.add(screenX(a.x, a.z), screenY(a.z) - 30, frand() * 3 - 1.5f, -1 - frand() * 2, 0.16f, 2.5f, 24, k & 1 ? 0xFFE0 : 0x07FF, 2);
        }
      }
      float dx = a.tx - a.x, dz = a.tz - a.z, d = sqrtf(dx * dx + dz * dz * 0.4f);
      a.moving = d > 0.025f;
      float turn = 0;
      if (a.moving) {
        float k = speed / d;
        if (k > 1) k = 1;
        a.x += dx * k, a.z += dz * k;
        turn = dx > 0.02f ? 1 : dx < -0.02f ? -1 : 0;
      } else if (a.act == Critter::CHAT && a.mate >= 0 && a.mate < n) {
        turn = c[a.mate].x > a.x ? 0.8f : -0.8f;
      } else if (st == ST_WORKING) {
        turn = 0;
      } else if (a.act == Critter::WANDER && (clock / 60 + i) % 3 == 0) {
        turn = (i & 1) ? 0.6f : -0.6f;
      }
      a.look += (turn - a.look) * 0.2f;
      a.hop += a.hopV;
      a.hopV -= 0.8f;
      if (a.hop <= 0) a.hop = 0, a.hopV = 0;
    }
    // nobody stands inside anybody else
    for (int i = 0; i < n; i++)
      for (int j = i + 1; j < n; j++) {
        float dx = c[j].x - c[i].x, dz = c[j].z - c[i].z;
        if (fabsf(dx) < 0.42f && fabsf(dz) < 0.2f) {
          float push = dx >= 0 ? 0.012f : -0.012f;
          c[i].x -= push, c[j].x += push;
          float pz = dz >= 0 ? 0.008f : -0.008f;
          c[i].z -= pz, c[j].z += pz;
          for (Critter *q : {&c[i], &c[j]}) {
            q->x = q->x < -0.92f && !q->moving ? -0.92f : q->x > 0.92f && !q->moving ? 0.92f : q->x;
            q->z = q->z < 0.05f ? 0.05f : q->z > 1 ? 1 : q->z;
          }
        }
      }
  }

  // ---- drawing ----
  void room(Canvas &cv, const Palette &p, int hour, uint32_t t) const {
    bool night = hour >= 19 || hour < 7;
    Color wall = mix(p.night, p.good, 62), wallHi = mix(p.night, p.good, 36), side = mix(p.night, p.good, 44);
    Color floor = mix(hex(0xb98a5c), p.night, night ? 120 : 70);
    if (!p.dark) {  // a light theme gets a light room
      wall = mix(p.bg, p.good, 70), wallHi = mix(p.bg, p.good, 30), side = mix(p.bg, p.good, 105);
      floor = mix(hex(0xd9ae7a), p.bg, night ? 30 : 70);
    }
    Color line = mix(floor, 0, 60);
    cv.gradient(0, 108, wallHi, wall);
    // side walls lean in, which is what makes it read as a box
    cv.triangle(0, 0, 22, 108, 0, 108, side);
    cv.rect(0, 0, 1, 108, side);
    cv.triangle(0, 108, 22, 108, 0, 150, side);
    cv.triangle(240, 0, 218, 108, 240, 108, side);
    cv.triangle(240, 108, 218, 108, 240, 150, side);
    cv.gradient(108, 240, mix(floor, 0, p.dark ? 70 : 35), floor);
    for (int i = -6; i <= 6; i++) cv.line(120 + i * 17, 108, 120 + i * 42, 240, 1.2f, line, 130);
    for (int y = 108, gap = 7; y < 240; y += gap, gap += 4) cv.rect(0, y, 240, 1, line, 90);
    cv.triangle(0, 108, 22, 108, 0, 150, side);
    cv.triangle(240, 108, 218, 108, 240, 150, side);
    cv.rect(22, 105, 196, 4, mix(wall, 0xFFFF, 40));
    // window
    Color frame = p.dark ? mix(p.fg, p.night, 60) : hex(0xb08a62);  // bare wood in a light room
    Color sky = night ? hex(0x141b3c) : hex(0x8fd3f4), low = night ? hex(0x2c3566) : hex(0xffd9a0);
    cv.round(86, 34, 68, 54, 8, frame);
    cv.round(90, 38, 60, 46, 5, sky);
    cv.round(90, 62, 60, 22, 5, low, 190);
    if (night) {
      cv.circle(136, 50, 7, hex(0xf4efd8));
      cv.circle(139, 48, 6, sky);
      for (int i = 0; i < 6; i++) cv.circle(96 + (i * 23) % 36, 44 + (i * 13) % 24, 1, 0xFFFF, 120 + (int)(110 * fabsf(sinf(t / 600.0f + i))));
    } else {
      cv.circle(134, 52, 8, hex(0xfff1b0));
      float cx = 96 + (t / 400) % 40;
      cv.ellipse(cx, 60, 10, 4, 0xFFFF, 200);
      cv.ellipse(cx + 6, 57, 6, 4, 0xFFFF, 200);
    }
    cv.rect(119, 38, 2, 46, frame);
    // rug, seen at the same slant as the floor
    cv.ellipse(120, 180, 78, 30, mix(p.bad, floor, 130));
    cv.ellipse(120, 180, 66, 24, mix(p.accent, floor, 120));
    cv.ellipse(120, 180, 42, 14, mix(p.fg, floor, 130));
  }
  // ---- decorations: one per tool, emptying as its plan is used up ----
  static int decorX(int tool) {
    static const int x[TOOLS] = {39, 176, 71, 208, 120};  // Claude, Codex, Copilot, Antigravity, pi
    return x[tool];
  }
  // What is left of the tighter of the two windows, 0..1, or -1 without a figure.
  static float left(const Meter &m) {
    int used = m.a > m.b ? m.a : m.b;
    return used < 0 ? -1 : clamp01(1 - used / 100.0f);
  }
  void decoration(Canvas &cv, const Palette &p, int tool, uint32_t t) const {
    const Meter &m = meter[tool];
    float x = decorX(tool), f = left(m), y = tool == 4 ? 88 : 104;  // pi's light sits on the sill
    if (!cv.visible(34, 112)) return;
    Color glass = p.dark ? mix(p.fg, p.night, 90) : mix(p.bg, p.fg, 70), wood = hex(0x8a623f);
    bool low = f >= 0 && f < 0.15f;
    if (focus == MAX_SESSIONS + tool) cv.glow(x, 82, 30, p.fg, 120);
    switch (tool) {
      case 0: {  // Claude: a jar of berries
        cv.round(x - 13, y - 36, 26, 36, 7, glass, 110);
        cv.round(x - 9, y - 41, 18, 6, 2, wood);
        int berries = f < 0 ? 0 : (int)ceilf(f * 12);
        for (int i = 0; i < berries; i++) {
          float bx = x - 7 + (i % 3) * 7 + (i / 3 & 1) * 1.5f, by = y - 5 - (i / 3) * 7.5f;
          cv.circle(bx, by, 3.8f, low ? p.warn : p.bad);
          cv.circle(bx - 1, by - 1.2f, 1, 0xFFFF, 190);
        }
        cv.rect((int)x - 10, (int)y - 32, 2, 24, 0xFFFF, 60);
        break;
      }
      case 1: {  // Codex: a fish tank whose water drains
        cv.rect((int)x - 17, (int)y - 4, 34, 4, wood);
        cv.round(x - 17, y - 34, 34, 30, 3, glass, 80);
        float h = f < 0 ? 0 : 27 * f;
        if (f > 0 && h < 4) h = 4;
        if (h > 0) {
          cv.rect((int)x - 15, (int)(y - 5 - h), 30, (int)h + 1, hex(0x3aa7d8), 190);
          cv.rect((int)x - 15, (int)(y - 5 - h), 30, 1, 0xFFFF, 150);
        }
        float swim = sinf(t / 900.0f), fy = h > 9 ? y - 5 - h / 2 + sinf(t / 400.0f) * 2 : y - 8;
        float fx_ = x + swim * 8, dir = cosf(t / 900.0f) > 0 ? 1 : -1;
        cv.ellipse(fx_, fy, 5, 3, low ? p.warn : p.accent);
        cv.triangle(fx_ - dir * 4, fy, fx_ - dir * 9, fy - 3, fx_ - dir * 9, fy + 3, low ? p.warn : p.accent);
        cv.circle(fx_ + dir * 2.5f, fy - 0.5f, 0.9f, p.ink);
        break;
      }
      case 2: {  // Copilot: a pinwheel; only a count is known, so it just turns
        cv.line(x, y, x, y - 24, 2.2f, wood);
        for (int i = 0; i < 4; i++) {
          float a = t / 700.0f + i * 1.5708f;
          const Color c[] = {hex(0x8f9dff), hex(0xc58cff), hex(0x6fc0ff), hex(0xff9ad5)};
          cv.triangle(x, y - 26, x + cosf(a) * 13, y - 26 + sinf(a) * 13, x + cosf(a + 0.9f) * 9, y - 26 + sinf(a + 0.9f) * 9, c[i]);
        }
        cv.circle(x, y - 26, 2.2f, p.fg);
        break;
      }
      case 3: {  // Antigravity: a floating star lamp
        float fy = y - 24 + sinf(t / 600.0f) * 3;
        cv.glow(x, fy, 18, hex(0xffe08a), f < 0 ? 70 : (int)(40 + 190 * f));
        for (int i = 0; i < 5; i++) {
          float a = i * 1.25664f, b = a + 0.628f, c = a - 0.628f;
          cv.triangle(x + sinf(a) * 10, fy - cosf(a) * 10, x + sinf(b) * 4.5f, fy - cosf(b) * 4.5f, x + sinf(c) * 4.5f, fy - cosf(c) * 4.5f, hex(0xf7d774));
        }
        cv.circle(x, fy, 4.8f, hex(0xf7d774));
        cv.ellipse(x, y - 1, 9, 2.5f, wood);
        break;
      }
      default: {  // pi: a mushroom night light
        cv.glow(x, y - 18, 20, hex(0xffb070), 110);
        cv.round(x - 5, y - 17, 10, 17, 4, p.fg);
        cv.ellipse(x, y - 19, 13, 8, hex(0xd9785f));
        cv.circle(x - 5, y - 21, 2, p.fg);
        cv.circle(x + 4, y - 23, 2.4f, p.fg);
      }
    }
    char b[12] = "";
    if (f >= 0) snprintf(b, sizeof b, "%d%%", (int)lroundf(f * 100));
    else if (m.count >= 0) snprintf(b, sizeof b, "%d", m.count);
    if (b[0]) cv.center(F_CAPTION, b, x, 44, low ? p.warn : p.fg);
  }
  void meterCard(Canvas &cv, const Palette &p, int tool) const {
    const Meter &m = meter[tool];
    cv.round(8, 162, 224, 72, 14, p.bg, 240);
    cv.text(F_BODY, toolName(tool), 18, 170, p.fg);
    if (m.a >= 0 || m.b >= 0) cv.right(F_CAPTION, "left", 222, 172, p.muted);
    if (m.a < 0 && m.b < 0) {
      char b[48];
      if (m.count >= 0) snprintf(b, sizeof b, "%d premium requests this month", m.count);
      else snprintf(b, sizeof b, "This tool records no usage");
      cv.text(F_CAPTION, b, 18, 196, p.muted);
      if (m.count >= 0) cv.text(F_CAPTION, "Allowance not recorded", 18, 214, p.muted);
      return;
    }
    for (int i = 0; i < 2; i++) {
      int used = i ? m.b : m.a, y = 194 + i * 20;
      unsigned reset = i ? m.br : m.ar;
      if (used < 0) continue;
      cv.text(F_CAPTION, i ? "Week" : "5 hours", 18, y, p.muted);
      cv.round(80, y + 2, 64, 7, 3.5f, p.surface);
      cv.round(80, y + 2, 64 * clamp01((100 - used) / 100.0f), 7, 3.5f, used > 85 ? p.warn : p.good);
      char b[32], w[12] = "";
      if (reset >= 2880) snprintf(w, sizeof w, "%ud", reset / 1440);
      else if (reset) ageText(w, sizeof w, reset * 60u);
      snprintf(b, sizeof b, "%d%% %s", used > 100 ? 0 : 100 - used, w);
      cv.right(F_CAPTION, b, 222, y, p.fg);
    }
  }
  void ball(Canvas &cv, const Palette &p) const {
    float k = scale(ballZ), x = screenX(ballX, ballZ), y = screenY(ballZ), r = 8 * k;
    cv.ellipse(x, y, r, r * 0.3f, 0, 80);
    float cy = y - r - ballY * k;
    cv.circle(x, cy, r, p.bad);
    cv.line(x - cosf(spin) * r * 0.8f, cy - sinf(spin) * r * 0.8f, x + cosf(spin) * r * 0.8f, cy + sinf(spin) * r * 0.8f, 2.5f * k, p.fg);
    cv.circle(x - r * 0.35f, cy - r * 0.35f, r * 0.2f, 0xFFFF, 200);
  }
  void toys(Canvas &cv, const Palette &p) const {
    float k = scale(0.82f), x = screenX(-0.85f, 0.82f), y = screenY(0.82f);
    cv.ellipse(x, y + 1, 13 * k, 4 * k, 0, 80);
    const Color col[] = {p.accent, p.good, p.bad, p.fg, p.warn};
    for (int i = 0; i < blocks && i < 5; i++) {
      float s = (15 - i) * k, by = y - (i + 1) * 9 * k;
      cv.round(x - s / 2, by, s, 9 * k, 2, col[i]);
      cv.rect((int)(x - s / 2) + 2, (int)by + 1, (int)s - 4, 2, 0xFFFF, 70);
    }
  }
  void creature(Canvas &cv, const Palette &p, int i, uint32_t t) const {
    const Critter &a = c[i];
    const Session &q = s[i];
    float k = scale(a.z), x = screenX(a.x, a.z), y = screenY(a.z), r = 21 * k;
    int st = q.state;
    Mood mood = STATE_MOODS[st];
    if (st == ST_IDLE && a.act == Critter::REST && !a.moving) mood = M_SLEEPY;
    if (st == ST_IDLE && a.act == Critter::CHAT && !a.moving && (clock / 20 + i) % 3 == 0) mood = M_HAPPY;
    if (i == focus) cv.ellipse(x, y + 1, r * 1.35f, r * 0.42f, p.fg, 120);
    if (st == ST_LIMIT) {  // a cushion to sleep on
      cv.ellipse(x, y + 1, r * 1.3f, r * 0.45f, mix(p.accent, p.night, 120));
      cv.ellipse(x, y - 2, r * 1.1f, r * 0.34f, mix(p.fg, p.night, 90));
    }
    if (a.fed) berry(cv, x, y - r * 3.4f + (20 - a.fed) * r * 0.1f, 5 * k, p);
    float sh = 1 - fminf(a.hop, 40) / 60;
    cv.ellipse(x, y + r * 0.04f, r * 0.95f * sh, r * 0.2f * sh, 0, 85);
    NibLook look{x, y - a.hop * k, r, q.stage, mood, t + (uint32_t)i * 977};
    look.species = q.species;
    look.tint = modelColor(q.species, q.model);
    look.look = a.look;
    look.shadow = 0;
    if (a.moving) look.run = t / 80.0f + i, look.y -= fabsf(sinf(t / 110.0f + i)) * 3 * k;
    if (st == ST_LIMIT && !a.moving) look.squash = 0.14f;
    if (st == ST_TIDYING) look.squash = 0.12f * sinf(t / 120.0f);
    if (st == ST_STALLED) look.tint = mix(look.tint, p.muted, 120);
    drawNib(cv, p, look);
    if (st == ST_WORKING && !a.moving) {  // a little laptop, sparks flying off the keys
      float w = r * 1.35f;
      cv.round(x - w / 2, y - r * 0.55f, w, r * 0.62f, 3, mix(p.fg, p.night, 90));
      cv.circle(x, y - r * 0.25f, r * 0.1f, look.tint);
      cv.round(x - w * 0.62f, y + r * 0.04f, w * 1.24f, r * 0.17f, 2, mix(p.fg, p.night, 40));
      for (int j = 0; j < 2; j++) {
        int ph = (clock * 3 + j * 17 + i * 7) % 30;
        cv.circle(x + (j ? 1 : -1) * (w * 0.6f + ph * 0.3f), y - r * 0.2f - ph * 0.5f, 1.8f, p.warn, 255 - ph * 8);
      }
    }
  }
  // The sign over a creature's head. Drawn after everyone, so nothing hides it.
  void bubble(Canvas &cv, const Palette &p, int i, uint32_t t) const {
    const Critter &a = c[i];
    int st = s[i].state;
    bool chat = st == ST_IDLE && a.act == Critter::CHAT && !a.moving && (clock / 30 + (a.mate > i)) % 2;
    if ((st == ST_IDLE && !chat) || (st == ST_WORKING && a.moving)) return;
    float k = scale(a.z), x = screenX(a.x, a.z) + 12 * k, y = screenY(a.z) - 21 * k * 2.45f - a.hop * k;
    if (y < 34) y = 34;
    float pulse = st == ST_REPLY ? 1.5f * sinf(t / 130.0f) : 0, r = (st == ST_REPLY ? 13 : 10) + pulse;
    Color back = st == ST_REPLY || st == ST_ERROR ? p.bad : st == ST_DONE ? p.good : st == ST_LIMIT || st == ST_STALLED ? p.warn : hex(0xf6f3ea);
    Color ink = back == hex(0xf6f3ea) ? hex(0x2a2f45) : hex(0xffffff);
    cv.circle(x - r * 0.7f, y + r * 0.95f, r * 0.22f, back);
    cv.circle(x, y, r, back);
    switch (st) {
      case ST_REPLY: cv.center(F_BODY, "?", x + 0.5f, (int)y - 7, ink); break;
      case ST_ERROR: cv.center(F_BODY, "!", x + 0.5f, (int)y - 7, ink); break;
      case ST_DONE:
        cv.line(x - 5, y, x - 1.5f, y + 4, 2.5f, ink);
        cv.line(x - 1.5f, y + 4, x + 5, y - 3, 2.5f, ink);
        break;
      case ST_THINKING:
        for (int j = -1; j <= 1; j++) cv.circle(x + j * 5.5f, y - fmaxf(0, sinf(t / 160.0f - j)) * 3, 2, ink);
        break;
      case ST_WORKING:  // a turning gear
        for (int j = 0; j < 6; j++) {
          float an = t / 500.0f + j * 1.0472f;
          cv.line(x, y, x + cosf(an) * 6.5f, y + sinf(an) * 6.5f, 2.6f, ink);
        }
        cv.circle(x, y, 4, ink);
        cv.circle(x, y, 1.8f, back);
        break;
      case ST_TIDYING: cv.arc(x, y, 5, 2.4f, fmodf(t / 900.0f, 1.0f), 0.7f, ink); break;
      case ST_STALLED:  // a clock that has stopped
        cv.arc(x, y, 6, 1.8f, 0, 1, ink);
        cv.line(x, y, x, y - 4, 1.8f, ink);
        cv.line(x, y, x + 3, y + 1, 1.8f, ink);
        break;
      case ST_LIMIT: {  // an empty battery, and the wait
        cv.round(x - 7, y - 4, 12, 8, 2, ink);
        cv.round(x - 5.5f, y - 2.5f, 9, 5, 1, back);
        cv.rect((int)x + 5, (int)y - 2, 2, 4, ink);
        if (s[i].reset) {
          char b[12];
          ageText(b, sizeof b, s[i].reset * 60u);
          float w = Canvas::width(F_CAPTION, b) + 10;
          cv.round(x + r - 2, y - 9, w, 18, 9, p.bg, 220);
          cv.text(F_CAPTION, b, x + r + 3, (int)y - 5, p.fg);
        }
        break;
      }
      default:  // chatting: a heart or a note
        if ((hashText(s[i].id) + clock / 60) & 1) heart(cv, x, y - 2, 4, p.bad);
        else {
          cv.circle(x - 2, y + 3, 2.8f, ink);
          cv.line(x + 0.5f, y + 3, x + 0.5f, y - 5, 1.6f, ink);
          cv.line(x + 0.5f, y - 5, x + 4, y - 3, 1.6f, ink);
        }
    }
  }
  void card(Canvas &cv, const Palette &p, int i) const {
    const Session &q = s[i];
    cv.round(8, 174, 224, 60, 14, p.bg, 238);
    cv.circle(23, 188, 5, modelColor(q.species, q.model));
    cv.text(F_BODY, petName(q.id), 34, 181, p.fg);
    cv.right(F_CAPTION, STATE_WORDS[q.state], 222, 183, stateColor(p, q.state));
    char b[64];
    bool same = q.species == SP_SPROUT || !strcmp(q.model, toolName(q.species));
    snprintf(b, sizeof b, "%s  %s", q.model, same ? "" : toolName(q.species));
    cv.fitted(F_CAPTION, b, 18, 201, 120, p.muted);
    if (q.usage >= 0) {
      snprintf(b, sizeof b, "%d%% left", q.usage > 100 ? 0 : 100 - q.usage);
      cv.right(F_CAPTION, b, 222, 201, q.usage > 85 ? p.warn : p.muted);
    }
    char age[12];
    ageText(age, sizeof age, q.age);
    cv.right(F_CAPTION, age, 222, 218, p.muted);
    cv.fitted(F_CAPTION, q.name, 18, 218, 170, p.fg);
  }
  void draw(Canvas &cv, const Palette &p, int hour, uint32_t t) const {
    room(cv, p, hour, t);
    for (int i = 0; i < TOOLS; i++)
      if (meter[i].shown) decoration(cv, p, i, t);
    // draw from the back of the room to the front
    int order[MAX_SESSIONS + 2], m = 0;
    float depth[MAX_SESSIONS + 2];
    auto put = [&](int what, float z) {
      int k = m++;
      while (k && depth[k - 1] > z) order[k] = order[k - 1], depth[k] = depth[k - 1], k--;
      order[k] = what, depth[k] = z;
    };
    for (int i = 0; i < n; i++) put(i, c[i].z);
    put(-1, ballZ);
    put(-2, 0.82f);
    for (int k = 0; k < m; k++) {
      if (order[k] == -1) ball(cv, p);
      else if (order[k] == -2) toys(cv, p);
      else creature(cv, p, order[k], t);
    }
    fx.draw(cv);
    for (int i = 0; i < n; i++) bubble(cv, p, i, t);
    if (focus < 0)
      for (int i = 0; i < n; i++)
        if (s[i].state == ST_REPLY) {
          float w = fminf(200, Canvas::width(F_CAPTION, s[i].name) + 20);
          cv.round(120 - w / 2, 212, w, 22, 11, p.bg, 230);
          cv.fitted(F_CAPTION, s[i].name, 130 - (int)w / 2, 218, (int)w - 20, p.fg);
          break;
        }
    if (focus >= MAX_SESSIONS) meterCard(cv, p, focus - MAX_SESSIONS);
    else if (focus >= 0 && focus < n) card(cv, p, focus);
  }
};
