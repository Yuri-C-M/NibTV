// Two one-touch games. step() runs 30 times a second; draw() only reads.
#pragma once
#include "nib.h"

static inline void gameCard(Canvas &cv, const Palette &p, const char *title, int score, int best, bool newBest, bool ready,
                            const char *hint, uint32_t t) {
  cv.round(30, ready ? 40 : 52, 180, ready ? 100 : 132, 18, p.surface, 240);
  if (ready) {
    cv.center(F_TITLE, title, 120, 60, p.fg);
    cv.center(F_BODY, hint, 120, 96, p.accent);
    char b[24];
    snprintf(b, sizeof b, "Best %d", best);
    cv.center(F_CAPTION, b, 120, 120, p.muted);
    return;
  }
  cv.center(F_CAPTION, newBest ? "New best!" : "Game over", 120, 66, newBest ? p.warn : p.muted);
  char b[24];
  snprintf(b, sizeof b, "%d", score);
  cv.center(F_HUGE, b, 120, 88, p.fg);
  snprintf(b, sizeof b, "Best %d", best);
  cv.center(F_CAPTION, b, 120, 145, p.muted);
  cv.center(F_CAPTION, "Tap to play again", 120, 165, p.accent, 150 + (int)(105 * fabsf(sinf(t / 400.0f))));
}

struct Hop {
  enum State { READY, RUN, CRASH, OVER } state = READY;
  static const int GROUND = 196, NX = 56;
  struct Thorn { float x; int w, h; bool passed; } th[3];
  float y = 0, vy = 0, speed = 5, scroll = 0, squash = 0, berryX = -50, berryY = 0;
  int score = 0, best = 0, crumbs = 0, wait = 0, buffer = 0, held = 0, shake = 0, clock = 0;
  bool down = false, newBest = false;
  Particles fx;

  bool playing() const { return state == RUN || state == CRASH; }
  void start() {
    state = RUN;
    y = vy = squash = 0;
    speed = 5;
    score = crumbs = buffer = shake = 0;
    newBest = false;
    berryX = -50;
    fx.clear();
    float x = 300;
    for (auto &t : th) t = make(x), x += 170 + frand() * 90;
  }
  Thorn make(float x) { return {x, 16 + rand() % 14, 22 + rand() % 18, false}; }
  void press() {
    down = true;
    if (state == READY || (state == OVER && wait <= 0)) start();
    else if (state == RUN) buffer = 6;  // a press just before landing still jumps
  }
  void release() { down = false; }
  // Returns true on the step the run ends.
  bool step() {
    clock++;
    fx.step();
    squash *= 0.75f;
    if (shake) shake--;
    if (wait) wait--;
    if (state == CRASH) {
      if (!wait) state = OVER, wait = 18;
      return false;
    }
    if (state == OVER && newBest && clock % 3 == 0) {
      fx.add(30 + frand() * 180, 30, frand() * 4 - 2, frand() * 2, 0.25f, 3, 40, rand() % 2 ? 0xFFE0 : 0xF81F, 2);
    }
    if (state != RUN) return false;
    scroll += speed;
    if (buffer) buffer--;
    if (buffer && y <= 0) {
      vy = 11.5f;
      held = 7;
      buffer = 0;
      squash = -0.22f;
    }
    if (y > 0 || vy > 0) {
      y += vy;
      bool floaty = down && held > 0 && vy > 0;  // hold a little longer to jump higher
      vy -= floaty ? 0.75f : 1.35f;
      if (held) held--;
      if (y <= 0) {
        y = vy = 0;
        squash = 0.25f;
        for (int i = 0; i < 5; i++) fx.add(NX - 12 + i * 6, GROUND, (i - 2) * 0.9f, -1 - frand(), 0.2f, 3, 10, 0xFFFF);
      }
    } else if (clock % 5 == 0) {
      fx.add(NX - 14, GROUND - 2, -speed * 0.5f, -frand(), 0.1f, 2.5f, 12, 0xFFFF);
    }
    float far = 0;
    for (auto &t : th) far = fmaxf(far, t.x);
    for (auto &t : th) {
      t.x -= speed;
      if (!t.passed && t.x + t.w < NX - 12) {
        t.passed = true;
        score++;
        speed = fminf(9.0f, speed + 0.12f);
      }
      if (t.x < -40) {
        t = make(fmaxf(280, far + speed * 24 + frand() * 110));
        far = t.x;
        if (berryX < -20 && rand() % 2) berryX = t.x + t.w / 2, berryY = GROUND - t.h - 34 - rand() % 14;
      }
      // Hit box is a little smaller than the drawing, in the player's favour.
      if (t.x + 4 < NX + 11 && t.x + t.w - 4 > NX - 11 && y < t.h - 7) {
        state = CRASH;
        wait = 14;
        shake = 10;
        newBest = score > best;
        if (newBest) best = score;
        for (int i = 0; i < 16; i++) fx.add(NX, GROUND - y - 16, frand() * 8 - 4, -frand() * 7, 0.5f, 4, 22, 0xFFFF);
        return true;
      }
    }
    berryX -= speed;
    if (fabsf(berryX - NX) < 20 && fabsf(berryY - (GROUND - y - 17)) < 22) {
      score++;
      crumbs++;
      for (int i = 0; i < 8; i++) fx.add(berryX, berryY, frand() * 5 - 2.5f, frand() * 5 - 3, 0.2f, 3, 14, 0xFFE0);
      berryX = -50;
    }
    return false;
  }
  void draw(Canvas &cv, const Palette &theme, int stage, uint32_t t) const {
    const Palette p = theme.atNight();
    int sx = shake ? (int)(sinf(shake * 2.3f) * shake * 0.7f) : 0;
    Color horizon = mix(p.night, p.accent, 120);
    cv.gradient(0, GROUND, p.night, horizon);
    // setting sun with slats
    cv.glow(176, 116, 80, p.warn, 90);
    cv.circle(176 + sx / 3, 116, 36, mix(p.warn, p.accent, 128));
    for (int i = 0; i < 5; i++) cv.rect(130, 118 + i * 7, 92, 1 + i / 2, mix(p.night, p.accent, 75 + i * 9));
    // two ranges of hills, moving at different speeds
    for (int layer = 0; layer < 2; layer++) {
      int gap = layer ? 130 : 180;
      int repeat = layer ? gap : 2 * gap;  // the far hills alternate tall and short, so they repeat every two
      float off = fmodf(scroll * (layer ? 0.3f : 0.12f), repeat);
      Color c = layer ? mix(p.night, p.good, 85) : mix(horizon, p.night, 150);
      for (int i = -1; i * gap - off < 270; i++) {
        float bx = i * gap - off + sx / 2;
        int h = layer ? 46 : (i & 1) ? 90 : 74;
        cv.triangle(bx - 25, GROUND, bx + gap * 0.5f, GROUND - h, bx + gap + 25, GROUND, c);
      }
    }
    cv.rect(0, GROUND, 240, 44, mix(p.night, p.ink, 120));
    cv.rect(0, GROUND, 240, 3, p.accent);
    float off = fmodf(scroll, 48);
    for (int i = 0; i < 7; i++) {
      cv.round(i * 48 - off + sx, GROUND + 12, 20, 4, 2, p.muted, 90);
      cv.round(i * 48 - off + 22 + sx, GROUND + 28, 10, 3, 1.5f, p.muted, 60);
    }
    if (state != READY)
      for (auto &o : th) {
        float x = o.x + sx;
        if (x > 250 || x + o.w < -10) continue;
        Color c = p.bad, hi = mix(p.bad, 0xFFFF, 90);
        cv.triangle(x - 4, GROUND, x + o.w * 0.2f, GROUND - o.h * 0.6f, x + o.w * 0.55f, GROUND, c);
        cv.triangle(x + o.w * 0.45f, GROUND, x + o.w * 0.82f, GROUND - o.h * 0.7f, x + o.w + 4, GROUND, c);
        cv.triangle(x + o.w * 0.14f, GROUND, x + o.w * 0.5f, GROUND - o.h, x + o.w * 0.86f, GROUND, c);
        cv.line(x + o.w * 0.5f, GROUND - o.h + 3, x + o.w * 0.34f, GROUND - o.h * 0.35f, 2, hi);
      }
    if (berryX > -20 && state != READY) {
      cv.glow(berryX + sx, berryY, 18, p.warn, 150);
      berry(cv, berryX + sx, berryY + sinf(t / 200.0f) * 2, 7, p);
    }
    NibLook n{float(NX + sx), GROUND + 1 - y, 18, stage, state >= CRASH ? M_HURT : M_IDLE, t};
    n.squash = squash;
    n.shadow = 0;
    if (state == RUN && y <= 0) n.run = scroll / 14;
    float sh = 1 - fminf(y, 60) / 90;
    cv.ellipse(NX + sx, GROUND + 3, 18 * sh, 4 * sh, 0, 120);
    drawNib(cv, p, n);
    fx.draw(cv);
    if (state == RUN || state == CRASH) {
      char b[12];
      snprintf(b, sizeof b, "%d", score);
      cv.center(F_TITLE, b, 121, 19, p.ink, 140);
      cv.center(F_TITLE, b, 120, 17, p.fg);
      if (crumbs) {
        snprintf(b, sizeof b, "+%d", crumbs);
        berry(cv, 196, 24, 6, p);
        cv.text(F_CAPTION, b, 208, 19, p.fg);
      }
    }
    if (state == READY) gameCard(cv, theme, "Hop", 0, best, false, true, "Tap to jump", t);
    if (state == OVER) {
      gameCard(cv, theme, "Hop", score, best, newBest, false, "", t);
      fx.draw(cv);
    }
  }
};

struct Stack {
  enum State { READY, RUN, OVER } state = READY;
  static const int H = 18, DEPTH = 9, MAX = 200;
  int16_t bx[MAX], bw[MAX];
  int n = 1, best = 0, combo = 0, wait = 0, flash = 0, clock = 0;
  float x = 0, dir = 4, cam = 0, fallX = 0, fallY = 0, fallV = 0;
  int fallW = 0, fallColor = 0;
  bool newBest = false;
  Particles fx;

  Stack() { reset(); }
  void reset() {
    n = 1;
    bx[0] = 55;
    bw[0] = 120;
    x = 0;
    dir = 4;
    cam = 0;
    combo = flash = fallW = 0;
    newBest = false;
    fx.clear();
  }
  bool playing() const { return state == RUN; }
  int score() const { return state == READY ? 0 : n - 1; }
  float levelY(int i) const { return 206 - i * H + cam; }
  // Returns true on the press that ends the game.
  bool press() {
    if (state != RUN) {
      if (wait <= 0) reset(), state = RUN;
      return false;
    }
    int w = bw[n - 1], px = bx[n - 1], at = (int)lroundf(x);
    int l = at > px ? at : px, r = at + w < px + w ? at + w : px + w;
    if (r <= l || n >= MAX - 1) {
      state = OVER;
      wait = 20;
      fallX = at, fallY = levelY(n), fallV = 0, fallW = w, fallColor = n;
      newBest = score() > best;
      if (newBest) best = score();
      return true;
    }
    if (abs(at - px) <= 4) {  // close enough: snaps into place and keeps its width
      l = px;
      r = l + w;
      combo++;
      flash = 12;
      if (combo >= 3 && w < 120) l -= 4, r += 4;  // three in a row win some width back
      for (int i = 0; i < 10; i++) fx.add(l + frand() * (r - l), levelY(n), frand() * 3 - 1.5f, -frand() * 3, 0.15f, 2.5f, 16, 0xFFFF);
    } else {
      combo = 0;
      fallW = w - (r - l);
      fallX = at < px ? at : r;
      fallY = levelY(n), fallV = 0, fallColor = n;
    }
    bx[n] = l;
    bw[n] = r - l;
    n++;
    float sp = fminf(8.5f, 4 + n * 0.14f);
    dir = n & 1 ? sp : -sp;
    x = n & 1 ? 0 : 230 - (r - l);
    return false;
  }
  void step() {
    clock++;
    fx.step();
    if (wait) wait--;
    if (flash) flash--;
    if (fallW) {
      fallV += 0.9f;
      fallY += fallV;
      if (fallY > 280) fallW = 0;
    }
    float want = n > 4 ? (n - 4) * H : 0;  // keeps the tower below the score
    cam += (want - cam) * 0.15f;  // the camera eases upward
    if (state == OVER && newBest && clock % 3 == 0)
      fx.add(30 + frand() * 180, 30, frand() * 4 - 2, frand() * 2, 0.25f, 3, 40, rand() % 2 ? 0xFFE0 : 0x07FF, 2);
    if (state != RUN) return;
    x += dir;
    int w = bw[n - 1];
    if (x < 0) x = 0, dir = fabsf(dir);
    if (x + w > 230) x = 230 - w, dir = -fabsf(dir);
  }
  static Color shade(const Palette &p, int i) {
    const Color c[] = {p.accent, p.warn, p.bad, mix(p.bad, p.fg, 140), p.fg, p.good};
    int k = i % 30;
    return mix(c[k / 5], c[(k / 5 + 1) % 6], (k % 5) * 51);
  }
  static void block(Canvas &cv, float fx_, float fy, int w, Color c) {
    int x = (int)fx_, y = (int)fy;
    if (w <= 0 || !cv.visible(y - DEPTH, y + H)) return;
    for (int k = 1; k <= DEPTH; k++) {
      cv.span(x + k, x + w + k, y - k, mix(c, 0xFFFF, 70), 255);
      cv.rect(x + w + k - 1, y - k + 1, 1, H - 1, mix(c, 0, 110));
    }
    cv.rect(x, y, w, H - 1, c);
    cv.rect(x, y + H - 4, w, 3, mix(c, 0, 45));
  }
  void draw(Canvas &cv, const Palette &theme, uint32_t t) const {
    const Palette p = theme.atNight();
    int high = n > 40 ? 40 : n;
    cv.gradient(0, 240, mix(p.night, 0, high * 4), mix(p.night, p.good, 130 - high * 3));
    for (int i = 0; i < high; i++) {  // stars come out as the tower grows
      int sx = (i * 89 + 13) % 240, sy = (i * 53 + (int)(cam / 4)) % 200;
      cv.circle(sx, sy, 1 + (i % 3 == 0), p.fg, 90 + (int)(80 * fabsf(sinf(t / 500.0f + i))));
    }
    cv.ellipse(125, levelY(0) + H + 2, 84, 9, 0, 110);
    for (int i = 0; i < n; i++) block(cv, bx[i], levelY(i), bw[i], shade(p, i));
    if (state == RUN) block(cv, x, levelY(n), bw[n - 1], shade(p, n));
    if (fallW) block(cv, fallX, fallY, fallW, mix(shade(p, fallColor), p.night, 80));
    if (flash) {
      float y = levelY(n - 1), g = (12 - flash) * 2.5f;
      cv.round(bx[n - 1] - g, y - g / 2, bw[n - 1] + 2 * g, H + g, 6, 0xFFFF, flash * 8);
    }
    fx.draw(cv);
    char b[24];
    if (state == RUN) {
      snprintf(b, sizeof b, "%d", score());
      cv.center(F_HUGE, b, 120, 20, p.fg);
      if (combo >= 2) {
        snprintf(b, sizeof b, "Perfect x%d", combo);
        cv.center(F_BODY, b, 120, 78, p.warn);
      }
    } else if (state == READY) {
      gameCard(cv, theme, "Stack", 0, best, false, true, "Tap to drop", t);
    } else {
      gameCard(cv, theme, "Stack", score(), best, newBest, false, "", t);
      fx.draw(cv);
    }
  }
};
