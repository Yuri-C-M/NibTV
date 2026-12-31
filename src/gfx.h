// A small anti-aliased renderer. The 240x240 screen is drawn in horizontal bands,
// so every shape only touches the rows of the band being built.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "fonts.h"

typedef uint16_t Color;  // RGB565

static inline Color rgb(int r, int g, int b) { return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3; }
static inline Color hex(uint32_t c) { return rgb(c >> 16 & 255, c >> 8 & 255, c & 255); }
// a: 0 keeps `under`, 255 gives `over`.
static inline Color mix(Color under, Color over, int a) {
  if (a <= 0) return under;
  if (a >= 255) return over;
  uint32_t k = (a + 4) >> 3;
  uint32_t u = (under | (uint32_t)under << 16) & 0x07E0F81F;
  uint32_t o = (over | (uint32_t)over << 16) & 0x07E0F81F;
  uint32_t m = ((((o - u) * k) >> 5) + u) & 0x07E0F81F;
  return m | m >> 16;
}
static inline int luma(Color c) { return ((c >> 11) * 8 * 3 + (c >> 5 & 63) * 4 * 6 + (c & 31) * 8) / 10; }
// Blends one colour over a run of pixels; the fixed half is worked out once.
static inline void blendRun(Color *p, int n, Color over, int a, int step = 1) {
  if (a <= 0) return;
  uint32_t k = a >= 255 ? 32 : (a + 4) >> 3, keep = 32 - k;
  uint32_t o = ((over | (uint32_t)over << 16) & 0x07E0F81F) * k;
  for (int i = 0; i < n; i += step) {
    uint32_t u = (p[i] | (uint32_t)p[i] << 16) & 0x07E0F81F;
    u = ((u * keep + o) >> 5) & 0x07E0F81F;
    p[i] = u | u >> 16;
  }
}
static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

struct Canvas {
  static const int W = 240, H = 240;
  Color *px = nullptr;  // W x rows
  int top = 0, rows = 40;

  bool visible(float y0, float y1) const { return y1 >= top && y0 < top + rows; }
  Color *row(int y) { return px + (y - top) * W; }
  void dot(int x, int y, Color c, int a) {
    if (x < 0 || x >= W || y < top || y >= top + rows) return;
    Color *p = row(y) + x;
    *p = mix(*p, c, a);
  }
  void span(int x0, int x1, int y, Color c, int a) {
    if (y < top || y >= top + rows) return;
    if (x0 < 0) x0 = 0;
    if (x1 > W) x1 = W;
    Color *p = row(y);
    if (a >= 255)
      for (int x = x0; x < x1; x++) p[x] = c;
    else
      blendRun(p + x0, x1 - x0, c, a);
  }
  void rect(int x, int y, int w, int h, Color c, int a = 255) {
    for (int j = y < top ? top : y; j < y + h && j < top + rows; j++) span(x, x + w, j, c, a);
  }
  void clear(Color c) { rect(0, 0, W, H, c); }
  // Vertical gradient with a dither, from (y0, a) to (y1, b). alpha fades as well.
  void gradient(int y0, int y1, Color a, Color b, int alpha0 = 255, int alpha1 = 255) {
    for (int y = y0 < top ? top : y0; y < y1 && y < top + rows; y++) {
      float t = float(y - y0) / (y1 - y0);
      Color *p = row(y);
      if (alpha0 == 255 && alpha1 == 255) {
        int k = (int)(t * 255) + (y & 1) * 3 - 4;
        uint32_t two = mix(a, b, k + (y & 1) * 6) | (uint32_t)mix(a, b, k + !(y & 1) * 6) << 16;
        uint32_t *q = (uint32_t *)p;
        for (int x = 0; x < W / 2; x++) q[x] = two;
        continue;
      }
      if (a == b) {
        int al = alpha0 + (int)((alpha1 - alpha0) * t) + (y & 1) * 3 - 4;
        blendRun(p, W, a, al + (y & 1) * 6, 2);
        blendRun(p + 1, W - 1, a, al + !(y & 1) * 6, 2);
        continue;
      }
      for (int x = 0; x < W; x++) {
        int d = ((x ^ y) & 1) * 6 + (y & 1) * 3 - 4;
        int k = (int)(t * 255) + d;
        int al = alpha0 + (int)((alpha1 - alpha0) * t) + d;
        p[x] = mix(p[x], mix(a, b, k), alpha0 == 255 && alpha1 == 255 ? 255 : al);
      }
    }
  }
  // Rounded rectangle; r = h/2 makes a pill, w = h = 2r a circle.
  void round(float x, float y, float w, float h, float r, Color c, int a = 255) {
    if (w <= 0 || h <= 0 || !visible(y - 1, y + h + 1)) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    float cx = x + w / 2, cy = y + h / 2, hw = w / 2 - r, hh = h / 2 - r;
    int y0 = (int)floorf(y), y1 = (int)ceilf(y + h);
    if (y0 < top) y0 = top;
    if (y1 > top + rows) y1 = top + rows;
    for (int j = y0; j < y1; j++) {
      float qy = fabsf(j + 0.5f - cy) - hh;
      int in0 = (int)ceilf(x + r + 0.5f), in1 = (int)floorf(x + w - r - 0.5f);
      if (qy > r - 0.5f || in1 <= in0) in0 = in1 = -1000;  // edge row: every pixel needs coverage
      else span(in0, in1, j, c, a);
      for (int i = (int)floorf(x); i < (int)ceilf(x + w); i++) {
        if (i == in0) i = in1;
        float qx = fabsf(i + 0.5f - cx) - hw;
        float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
        float d = (ox > 0 && oy > 0) ? sqrtf(ox * ox + oy * oy) - r : (qx > qy ? qx : qy) - r;
        float cov = 0.5f - d;
        if (cov > 0) dot(i, j, c, cov >= 1 ? a : (int)(cov * a));
      }
    }
  }
  void circle(float x, float y, float r, Color c, int a = 255) { round(x - r, y - r, 2 * r, 2 * r, r, c, a); }
  void ellipse(float x, float y, float rx, float ry, Color c, int a = 255) {
    if (rx <= 0 || ry <= 0 || !visible(y - ry - 1, y + ry + 1)) return;
    int y0 = (int)floorf(y - ry), y1 = (int)ceilf(y + ry);
    if (y0 < top) y0 = top;
    if (y1 > top + rows) y1 = top + rows;
    float m = rx < ry ? rx : ry, irx = 1 / rx;
    for (int j = y0; j < y1; j++) {
      float v = (j + 0.5f - y) / ry;
      float k = 1 - 0.6f / m, in = k * k - v * v;
      int in0 = -1000, in1 = -1000;
      if (k > 0 && in > 0) {
        float half = rx * sqrtf(in);
        in0 = (int)ceilf(x - half), in1 = (int)floorf(x + half);
        if (in1 > in0) span(in0, in1, j, c, a);
        else in0 = -1000;
      }
      for (int i = (int)floorf(x - rx); i < (int)ceilf(x + rx); i++) {
        if (i == in0) i = in1;
        float u = (i + 0.5f - x) * irx;
        float cov = 0.5f - (sqrtf(u * u + v * v) - 1) * m;
        if (cov > 0) dot(i, j, c, cov >= 1 ? a : (int)(cov * a));
      }
    }
  }
  // Soft radial light.
  void glow(float x, float y, float r, Color c, int a) {
    if (!visible(y - r, y + r)) return;
    float inv = 1 / (r * r);
    for (int j = (int)(y - r); j < y + r; j++) {
      if (j < top || j >= top + rows) continue;
      for (int i = (int)(x - r); i < x + r; i++) {
        float d = ((i - x) * (i - x) + (j - y) * (j - y)) * inv;
        if (d < 1) dot(i, j, c, (int)((1 - d) * (1 - d) * a) + (((i ^ j) & 1) ? 2 : 0));
      }
    }
  }
  // Thick line with round ends.
  void line(float x0, float y0, float x1, float y1, float width, Color c, int a = 255) {
    float r = width / 2;
    float lo = (y0 < y1 ? y0 : y1) - r - 1, hi = (y0 > y1 ? y0 : y1) + r + 1;
    if (!visible(lo, hi)) return;
    float dx = x1 - x0, dy = y1 - y0, len = dx * dx + dy * dy;
    float ilen = len > 0 ? 1 / len : 0;
    int ya = (int)lo < top ? top : (int)lo, yb = (int)hi + 1 > top + rows ? top + rows : (int)hi + 1;
    float left = (x0 < x1 ? x0 : x1) - r - 1, right = (x0 > x1 ? x0 : x1) + r + 1;
    float slope = 0, reach = 1e6f;  // how far from its centre the line can touch a row
    if (fabsf(dy) > 0.5f) slope = dx / dy, reach = (r + 1) * sqrtf(len) / fabsf(dy) + 1;
    for (int j = ya; j < yb; j++) {
      float mid = x0 + (j + 0.5f - y0) * slope;
      int from = (int)(mid - reach > left ? mid - reach : left), to = (int)(mid + reach < right ? mid + reach : right);
      for (int i = from; i <= to; i++) {
        float px_ = i + 0.5f - x0, py_ = j + 0.5f - y0;
        float t = clamp01((px_ * dx + py_ * dy) * ilen);
        float ex = px_ - t * dx, ey = py_ - t * dy;
        float cov = r + 0.5f - sqrtf(ex * ex + ey * ey);
        if (cov > 0) dot(i, j, c, cov >= 1 ? a : (int)(cov * a));
      }
    }
  }
  // Ring segment. Angles in turns, clockwise from 12 o'clock.
  void arc(float x, float y, float r, float width, float from, float sweep, Color c, int a = 255) {
    if (sweep <= 0 || !visible(y - r - width, y + r + width)) return;
    int n = (int)(sweep * r * 1.6f) + 1;
    float px0 = x + r * sinf(from * 6.28319f), py0 = y - r * cosf(from * 6.28319f);
    if (a >= 255) {
      for (int i = 1; i <= n; i++) {
        float t = (from + sweep * i / n) * 6.28319f;
        float px1 = x + r * sinf(t), py1 = y - r * cosf(t);
        line(px0, py0, px1, py1, width, c);
        px0 = px1, py0 = py1;
      }
    } else {  // translucent: one pass per pixel, so overlaps do not darken
      for (int j = (int)(y - r - width); j <= y + r + width; j++) {
        if (j < top || j >= top + rows) continue;
        for (int i = (int)(x - r - width); i <= x + r + width; i++) {
          float ex = i + 0.5f - x, ey = j + 0.5f - y;
          float cov = width / 2 + 0.5f - fabsf(sqrtf(ex * ex + ey * ey) - r);
          if (cov <= 0) continue;
          float t = atan2f(ex, -ey) / 6.28319f - from;
          t -= floorf(t);
          if (t <= sweep) dot(i, j, c, cov >= 1 ? a : (int)(cov * a));
        }
      }
    }
  }
  void triangle(float ax, float ay, float bx, float by, float cx, float cy, Color col, int a = 255) {
    float lo = fminf(ay, fminf(by, cy)), hi = fmaxf(ay, fmaxf(by, cy));
    if (!visible(lo, hi)) return;
    float s = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax) < 0 ? -1 : 1;
    const float v[3][4] = {{ax, ay, bx, by}, {bx, by, cx, cy}, {cx, cy, ax, ay}};
    float n[3][3];
    for (int k = 0; k < 3; k++) {
      float dx = v[k][2] - v[k][0], dy = v[k][3] - v[k][1], l = sqrtf(dx * dx + dy * dy) + 1e-4f;
      n[k][0] = -dy / l * s, n[k][1] = dx / l * s, n[k][2] = -(n[k][0] * v[k][0] + n[k][1] * v[k][1]);
    }
    float left = fminf(ax, fminf(bx, cx)), right = fmaxf(ax, fmaxf(bx, cx)), inv[3];
    for (int k = 0; k < 3; k++) inv[k] = fabsf(n[k][0]) > 1e-4f ? 1 / n[k][0] : 0;
    int ya = (int)lo < top ? top : (int)lo, yb = (int)hi < top + rows - 1 ? (int)hi : top + rows - 1;
    for (int j = ya; j <= yb; j++) {
      if (j < top || j >= top + rows) continue;
      float from = -1e9f, to = 1e9f;  // pixels fully inside all three edges
      float first = left, last = right;  // pixels touched at all
      for (int k = 0; k < 3; k++) {
        float rest = n[k][1] * (j + 0.5f) + n[k][2] - 0.5f;
        float edge = -rest * inv[k] - 0.5f, soft = fabsf(inv[k]) + 1;
        if (n[k][0] > 1e-4f) {
          if (edge > from) from = edge;
          if (edge - soft > first) first = edge - soft;
        } else if (n[k][0] < -1e-4f) {
          if (edge < to) to = edge;
          if (edge + soft < last) last = edge + soft;
        } else if (rest < 0) to = -1e9f;
      }
      int in0 = -1000, in1 = -1000;
      if (to > from + 1) {
        in0 = (int)ceilf(from), in1 = (int)floorf(to);
        if (in1 > in0) span(in0, in1, j, col, a);
        else in0 = -1000;
      }
      for (int i = (int)first; i <= (int)last; i++) {
        if (i == in0) i = in1;
        float m = 1e9f;
        for (int k = 0; k < 3; k++) m = fminf(m, n[k][0] * (i + 0.5f) + n[k][1] * (j + 0.5f) + n[k][2]);
        float cov = m + 0.5f;
        if (cov > 0) dot(i, j, col, cov >= 1 ? a : (int)(cov * a));
      }
    }
  }
  // Full-screen picture, optionally faded over what is there.
  void picture(const Color *img, int a = 255) {
    for (int y = top; y < top + rows; y++) {
      const Color *s = img + y * W;
      Color *p = row(y);
      if (a >= 255) memcpy(p, s, W * 2);
      else
        for (int x = 0; x < W; x++) p[x] = mix(p[x], s[x], a);
    }
  }

  // ---- text ----
  static int width(const Font &f, const char *s) {
    int w = 0;
    for (; *s; s++) w += f.g[(uint8_t)(*s >= 32 && *s < 127 ? *s : '?') - 32].adv;
    return w;
  }
  // y is the top of a capital letter. Text outside [x0, x1) is cut off.
  void text(const Font &f, const char *s, float x, int y, Color c, int a = 255, int x0 = 0, int x1 = W) {
    int base = y + f.cap, pen = (int)lroundf(x);
    if (!visible(base - f.ascent - 4, base + f.ascent / 2)) return;
    for (; *s; s++) {
      const Glyph &g = f.g[(uint8_t)(*s >= 32 && *s < 127 ? *s : '?') - 32];
      const uint8_t *bits = f.bits + g.at;
      for (int j = 0; j < g.h; j++) {
        int py = base + g.y + j;
        if (py < top || py >= top + rows) continue;
        for (int i = 0; i < g.w; i++) {
          int k = j * g.w + i;
          int v = (k & 1) ? bits[k >> 1] & 15 : bits[k >> 1] >> 4;
          int px_ = pen + g.x + i;
          if (v && px_ >= x0 && px_ < x1) dot(px_, py, c, v * 17 * a / 255);
        }
      }
      pen += g.adv;
    }
  }
  void center(const Font &f, const char *s, float cx, int y, Color c, int a = 255) {
    text(f, s, cx - width(f, s) / 2.0f, y, c, a);
  }
  void right(const Font &f, const char *s, float rx, int y, Color c, int a = 255) {
    text(f, s, rx - width(f, s), y, c, a);
  }
  // Ends in ".." when the text is wider than the box.
  void fitted(const Font &f, const char *s, int x, int y, int w, Color c) {
    if (width(f, s) <= w) return text(f, s, x, y, c);
    char b[64];
    size_t n = strlen(s) < 60 ? strlen(s) : 60;
    do {
      memcpy(b, s, --n);
      strcpy(b + n, "..");
    } while (n && width(f, b) > w);
    text(f, b, x, y, c);
  }
  // Scrolls, with a pause at the start, when the text is wider than the box.
  void marquee(const Font &f, const char *s, int x, int y, int w, Color c, uint32_t t) {
    int tw = width(f, s);
    if (tw <= w) return text(f, s, x, y, c);
    int period = tw + 40, off = (int)(t / 30 % (period + 50)) - 50;
    if (off < 0) off = 0;
    text(f, s, x - off, y, c, 255, x, x + w);
    text(f, s, x - off + period, y, c, 255, x, x + w);
  }
};
