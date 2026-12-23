// seasonal_particles.h: falling seasonal particles for BlockGrid.
//
// Spring: cherry petals tumbling on a gusting wind, some pale pink to white.
// Summer: fireflies at three distances, and a golden willow firework for a new block.
// Autumn: maple and ginkgo leaves swinging and turning as they fall.
// Winter: snow in three depths pushed by the wind, with the odd sparkling crystal.
//
// A port of the simulator's particle code (its "falling" module), which was
// designed in the particle lab: same shapes, colours, speeds and timings.
// Particles are drawn FIRST, right after the screen is cleared; everything
// drawn afterwards (title, chain, price, sats) covers them, so they fall
// behind the data. Each pixel overwrites what's under it: the panel's buffer
// can't be read back. Works with any Adafruit-GFX-style display that has
// drawPixel(x, y, uint16_t) and color565(r, g, b).
//
// Usage:
//   falling::setSeason(falling::seasonForMonth(month));   // 0 spring, 1 summer, 2 autumn, 3 winter
//   ... in the draw function, right after clearScreen():
//   falling::draw(display);                                // moves them on by the time since the last call
//   falling::flurry();                                     // a new block: a flurry, or in summer a firework
#pragma once
#include <Arduino.h>
#include <math.h>
#include <string.h>

namespace falling {

// ───────── settings ─────────
inline int W = 96, H = 48;            // display size (setSize() for other panels)
inline float strength = 0.7f;         // brightness of the particles behind the data (0..1)
inline bool enabled = true;

inline void setSize(int w, int h) { W = w; H = h; }

// ───────── internals ─────────
constexpr int MAXF = 150;             // particles at once (about 8 KB)
// One particle. The general-purpose fields a..f mean different things per
// season; see each season's spawn().
struct P {
  float x, y, vx, vy;
  float a, b, c, d, e, f;
  float born, life;
  uint8_t r, g, b2;                   // colour
  uint8_t kind, depth;
};
inline P parts[MAXF];
inline int n = 0;
inline int season = 0;
inline bool started = false;
inline float now = 0;                 // seconds since the first frame
inline uint32_t lastMs = 0;

inline uint32_t rs = 0x9E3779B9;
inline float rnd01() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs & 0xFFFFFF) / 16777216.f; }
inline float rnd(float a, float b) { return a + rnd01() * (b - a); }

struct C3 { uint8_t r, g, b; };
template <int N> inline C3 pickOf(const C3 (&a)[N]) { return a[(int)(rnd01() * N) % N]; }
inline void setC(P &p, C3 c) { p.r = c.r; p.g = c.g; p.b2 = c.b; }

// A slow, gusting wind shared by everything in a season: -1..1.
inline float gust(float t) { return sinf(t * .23f) * .6f + sinf(t * .61f + 1.7f) * .3f + sinf(t * 1.37f + .4f) * .1f; }

// One LED at (fx, fy): colour (r, g, b) at alpha a on black, scaled by the
// strength. Rounds like the simulator (half up).
template <class D> inline void px(D *d, float fx, float fy, float r, float g, float b, float a) {
  const int x = (int)floorf(fx + .5f), y = (int)floorf(fy + .5f);
  if (x < 0 || y < 0 || x >= W || y >= H || a <= 0) return;
  a *= strength;
  auto c8 = [](float v) -> uint8_t { return v <= 0 ? 0 : v >= 255 ? 255 : (uint8_t)(v + .5f); };
  d->drawPixel(x, y, d->color565(c8(r * a), c8(g * a), c8(b * a)));
}

// Rows of '#' (colour), '+' (darker: shadow side or vein) and 'o' (light
// edge), centred on (x, y); mirrored when flip.
template <class D, int R> inline void sprite(D *d, const char *const (&rows)[R], float x, float y, C3 c, float a, bool flip, float k = 1) {
  const int w = strlen(rows[0]);
  for (int r = 0; r < R; r++) for (int q = 0; q < w; q++) {
    const char ch = rows[r][flip ? w - 1 - q : q];
    const float sx = x + q - (w >> 1), sy = y + r - (R >> 1);
    if (ch == '#') px(d, sx, sy, c.r * k, c.g * k, c.b * k, a);
    else if (ch == '+') px(d, sx, sy, c.r * k * .55f, c.g * k * .55f, c.b * k * .55f, a);
    else if (ch == 'o') px(d, sx, sy, fminf(255, c.r * k + 60), fminf(255, c.g * k + 60), fminf(255, c.b * k + 60), a);
  }
}

// A colour with room for fractions, and a mix of two (k = 0 is a, 1 is b).
struct F3 { float r, g, b; };
inline F3 mix(F3 a, F3 b, float k) { return { a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k }; }

inline P *add() { return n < MAXF ? &parts[n++] : nullptr; }

// ───────── spring: cherry petals on the wind ─────────
// depth 1 = near; a = drift, b = rot, c = spin, d = phase; kind 1 = a lighter
// accent petal (about one in six), e = how white it is (0 pale pink, 1 white).
const C3 PINK[4] = { { 255, 70, 150 }, { 255, 95, 170 }, { 245, 45, 130 }, { 255, 125, 185 } };   // saturated, so they stay pink when dimmed
const char *const PETAL0[2] = { "o#", "#+" };   // flat
const char *const PETAL1[2] = { "#o", "+#" };   // flat, the other way
const char *const PETAL2[2] = { "#", "o" };     // tilted
const char *const PETAL3[1] = { "o#" };         // edge-on
constexpr F3 PALE = { 255, 170, 205 }, WHITE = { 255, 245, 248 };
constexpr float PALE_SHARE = .16f;

// Rows in three colours: '#' petal, 'o' lit edge, '+' shaded side.
template <class D, int R> inline void petal(D *d, const char *const (&rows)[R], float x, float y, F3 c, F3 lit, F3 shade, bool flip) {
  const int w = strlen(rows[0]);
  for (int r = 0; r < R; r++) for (int q = 0; q < w; q++) {
    const char ch = rows[r][flip ? w - 1 - q : q];
    const F3 &k = ch == '#' ? c : ch == 'o' ? lit : shade;
    px(d, x + q - (w >> 1), y + r - (R >> 1), k.r, k.g, k.b, 1);
  }
}
inline void springSpawn(P &p, bool anyY) {
  p.depth = rnd01() > .55f; p.x = rnd(-10, W + 2); p.y = anyY ? rnd(-4, H) : rnd(-6, -2);
  p.vy = p.depth ? rnd(7, 11) : rnd(4, 6.5f); p.a = rnd(4, 8); p.b = rnd(0, 6.3f); p.c = rnd(2.5f, 5) * (rnd01() < .5f ? -1 : 1);
  setC(p, pickOf(PINK)); p.kind = rnd01() < PALE_SHARE; p.e = rnd01(); p.d = rnd(0, 6.3f);
}
inline bool springStep(P &p, float dt, float t) {
  const float w = gust(t) * (p.depth ? 14 : 8);
  p.y += p.vy * dt * (1 + .25f * sinf(p.b * 2)); p.x += (p.a + w + sinf(t * 1.7f + p.d) * 3) * dt; p.b += p.c * dt;
  return !(p.y > H + 4 || p.x > W + 8 || p.x < -14);
}
template <class D> inline void springDraw(D *d, P &p) {
  F3 c = { (float)p.r, (float)p.g, (float)p.b2 }, lit, shade;
  if (p.kind) {
    c = mix(PALE, WHITE, p.e); lit = WHITE;
    shade = mix(PALE, WHITE, p.e * .5f); shade = { shade.r * .7f, shade.g * .7f, shade.b * .7f };
  } else {
    lit = { fminf(255, c.r + 60), fminf(255, c.g + 60), fminf(255, c.b + 60) };
    shade = { c.r * .55f, c.g * .55f, c.b * .55f };
  }
  if (!p.depth) { px(d, p.x, p.y, c.r, c.g, c.b, .7f); return; }
  const float ph = fmodf(fmodf(p.b, 6.283f) + 6.283f, 6.283f);
  const int frame = (int)floorf(ph / 6.283f * 4) % 4;
  const bool flip = p.c < 0;
  if (frame == 0) petal(d, PETAL0, p.x, p.y, c, lit, shade, flip);
  else if (frame == 1) petal(d, PETAL1, p.x, p.y, c, lit, shade, flip);
  else if (frame == 2) petal(d, PETAL2, p.x, p.y, c, lit, shade, flip);
  else petal(d, PETAL3, p.x, p.y, c, lit, shade, flip);
}

// ───────── summer: fireflies at three distances, golden willow fireworks ─────────
// kind 0 firefly: depth 0 far, 1 middle, 2 near; a = seconds between flashes,
// d = phase. kind 2 rocket: a = burst height, b = wait before launch. kind 3
// spark of the willow.
const C3 FIREFLY_C[4] = { { 190, 255, 120 }, { 215, 255, 95 }, { 255, 235, 85 }, { 255, 195, 65 } };   // green-yellow to amber
constexpr F3 EMBER = { 255, 130, 30 };           // what a flash cools to as it fades
inline float bright() { return 1 / strength; }   // fireworks at full brightness, whatever the strength

inline void rocket(float t, float delay) {
  P *p = add(); if (!p) return;
  p->kind = 2; p->x = rnd(18, W - 18); p->y = H + 1; p->vy = -rnd(40, 48); p->a = rnd(12, 22); p->b = delay; p->born = t;
}
inline void ring(float x, float y, float t, int cnt, float v0, float life) {
  const float off = rnd(0, 6.3f);
  for (int i = 0; i < cnt; i++) {
    P *p = add(); if (!p) return;
    const float a = off + i / (float)cnt * 6.283f + rnd(-.06f, .06f), v = v0 * rnd(.88f, 1.05f);
    p->kind = 3; p->x = x; p->y = y; p->vx = cosf(a) * v; p->vy = sinf(a) * v; p->born = t; p->life = life * rnd(.85f, 1.15f);
  }
}
inline void summerSpawn(P &p, float t) {
  const float dd = rnd01(); p.kind = 0; p.depth = dd < .45f ? 0 : dd < .8f ? 1 : 2;
  p.x = rnd(-4, W + 4); p.y = rnd(4, H); p.vx = rnd(-1, 1); p.vy = rnd(-2, 2);
  p.d = rnd(0, 6.3f); p.a = rnd(2.6f, 4.6f); setC(p, pickOf(FIREFLY_C)); p.born = t;
}
inline bool summerStep(P &p, float dt, float t) {
  if (p.kind == 2) {
    if (p.b > 0) { p.b -= dt; return true; }
    p.y += p.vy * dt; p.vy += 14 * dt;                   // slowing as it climbs
    if (p.y <= p.a || p.vy >= -6) { const float x = p.x, y = p.y; ring(x, y, t, 16, 25, 3.1f); ring(x, y, t, 9, 13, 2.8f); return false; }
    return true;
  }
  if (p.kind == 3) {
    const float drag = powf(.22f, dt);
    p.vx *= drag; p.vy = p.vy * drag + 17 * dt; p.x += p.vx * dt; p.y += p.vy * dt;
    return t - p.born < p.life;
  }
  static const float PACE[3] = { .5f, .9f, 1.5f };       // the near ones move faster
  const float k = PACE[p.depth];
  p.y += p.vy * k * dt; p.x += (p.vx + sinf(t * 1.3f + p.d) * 4) * k * dt;
  return !(p.y > H + 6 || p.y < -4 || p.x < -10 || p.x > W + 10 || t - p.born > 9);
}
template <class D> inline void summerDraw(D *d, P &p, float t) {
  if (p.kind == 2) {
    if (p.b > 0) return;
    px(d, p.x, p.y + 2, 255, 140, 60, .25f * bright()); px(d, p.x, p.y + 1, 255, 170, 80, .5f * bright()); px(d, p.x, p.y, 255, 230, 170, bright()); return;
  }
  if (p.kind == 3) {                                     // gold, with a long tail that hangs and droops
    const float age = (t - p.born) / p.life;
    if (age >= 1) return;
    if (age < .06f) { px(d, p.x, p.y, 255, 255, 240, bright()); return; }   // white-hot for the first instant
    const float a = (1 - age * age) * bright();
    for (int k = 5; k >= 1; k--) px(d, p.x - p.vx * .06f * k, p.y - p.vy * .06f * k, 255, 150, 40, a * .6f * (1 - k / 6.f));
    px(d, p.x, p.y, 255, 185, 70, a); return;
  }
  // A firefly: on in a blink, a slow fade, then dark until its next flash.
  static const float FADE[3] = { 1.8f, 2.1f, 2.4f };
  const float u = fmodf(t + p.d * 3, p.a), a = u < .15f ? u / .15f : fmaxf(0, 1 - (u - .15f) / FADE[p.depth]);
  if (a <= .02f) return;
  const F3 c = mix(EMBER, F3{ (float)p.r, (float)p.g, (float)p.b2 }, fminf(1, a * 1.4f));
  auto dot = [&](int dx, int dy, float k) { px(d, p.x + dx, p.y + dy, c.r, c.g, c.b, a * k); };
  if (p.depth == 0) { dot(0, 0, .6f); return; }
  const float side = p.depth == 1 ? .21f : .45f;
  dot(-1, 0, side); dot(1, 0, side);
  if (p.depth == 2) { dot(0, -1, .4f); dot(0, 1, .4f); }
  dot(0, 0, p.depth == 1 ? .85f : 1);
}

// ───────── autumn: maple and ginkgo ─────────
// depth 0 far speck, 1 middle, 2 near. a = start x, b = swing size, c = swing
// speed, d = swing phase, e = wind drift, f = turn angle, vx = turn speed;
// kind 1 = ginkgo (about a third of the leaves), 0 = maple.
const char *const MAPLE_NEAR[7]  = { "...#...", "#..#..#", "##.#.##", ".#####.", "#######", "..#+#..", "...+..." };   // a solid palm with pointed lobes
const char *const MAPLE_MID[5]   = { "..#..", "#.#.#", "#####", ".#+#.", "..+.." };
const char *const GINKGO_NEAR[6] = { "###.###", "#######", ".#####.", "..###..", "...+...", "...+..." };   // a fan, notched at the top, on a stalk
const char *const GINKGO_MID[4]  = { "##.##", "#####", ".###.", "..+.." };
const C3 MAPLE_C[6]  = { { 215, 25, 30 }, { 235, 50, 25 }, { 190, 15, 40 }, { 245, 70, 20 }, { 165, 20, 45 }, { 225, 35, 30 } };
const C3 GINKGO_C[4] = { { 255, 200, 30 }, { 250, 180, 20 }, { 255, 215, 60 }, { 235, 205, 40 } };
constexpr float GINKGO_SHARE = .35f;

// A leaf's rows centred on (x, y), squeezed sideways to |w| of its width and
// mirrored when w < 0: a leaf turning over.
template <class D, int R> inline void leaf(D *d, const char *const (&rows)[R], float x, float y, float w, C3 c, float a) {
  const int cw = strlen(rows[0]); const float cx = (cw - 1) / 2.f, cy = (R - 1) / 2.f;
  for (int r = 0; r < R; r++) for (int q = 0; q < cw; q++) {
    const char ch = rows[r][q];
    if (ch == '.') continue;
    const float k = ch == '+' ? .5f : 1;
    px(d, x + (q - cx) * w, y + r - cy, c.r * k, c.g * k, c.b * k, a);
  }
}
// A start where it won't land on another leaf: the best of a few tries.
inline float clearX(float y) {
  float best = rnd(-2, W + 2), bestGap = -1;
  for (int k = 0; k < 6; k++) {
    const float x = rnd(-2, W + 2);
    float gap = 99;
    for (int i = 0; i < n; i++) if (parts[i].depth > 0 && fabsf(parts[i].y - y) < 12) gap = fminf(gap, fabsf(parts[i].x - x));
    if (gap > bestGap) { best = x; bestGap = gap; }
  }
  return best;
}
inline void autumnSpawn(P &p, bool anyY) {
  const float dd = rnd01(); p.y = anyY ? rnd(-5, H) : rnd(-8, -4);
  p.a = clearX(p.y);                 // depth is still 0 here, so this leaf doesn't count itself
  p.depth = dd < .4f ? 0 : dd < .75f ? 1 : 2;
  static const float AMP[3] = { 2, 4, 7 }, VY[3] = { 4.5f, 6.5f, 8.5f };
  p.b = AMP[p.depth] * rnd(.7f, 1.3f); p.c = rnd(1.1f, 1.7f); p.d = rnd(0, 6.3f); p.vy = VY[p.depth] * rnd(.85f, 1.15f); p.e = 0;
  p.f = rnd(0, 6.3f); p.vx = rnd(.45f, .9f) * (rnd01() < .5f ? -1 : 1);
  p.kind = rnd01() < GINKGO_SHARE; setC(p, p.kind ? pickOf(GINKGO_C) : pickOf(MAPLE_C));
  p.x = p.a;
}
inline bool autumnStep(P &p, float dt, float t) {
  p.d += p.c * dt * 2.2f; p.f += p.vx * dt; p.e += gust(t) * 5 * dt;
  const float sw = cosf(p.d);
  p.y += p.vy * dt * (.45f + .9f * (1 - fabsf(sw)));   // faster through the middle of the swing, hanging at the ends
  p.x = p.a + p.b * sinf(p.d) + p.e;
  return !(p.y > H + 6 || p.x < -12 || p.x > W + 12);
}
template <class D> inline void autumnDraw(D *d, P &p) {
  const C3 c = { p.r, p.g, p.b2 };
  if (p.depth == 0) { px(d, p.x, p.y, c.r, c.g, c.b, .5f); return; }
  const float sx = cosf(p.f), w = (sx < 0 ? -1 : 1) * fmaxf(.2f, fabsf(sx));
  if (p.kind) { if (p.depth == 2) leaf(d, GINKGO_NEAR, p.x, p.y, w, c, 1); else leaf(d, GINKGO_MID, p.x, p.y, w, c, .75f); }
  else        { if (p.depth == 2) leaf(d, MAPLE_NEAR, p.x, p.y, w, c, 1);  else leaf(d, MAPLE_MID, p.x, p.y, w, c, .75f); }
}

// ───────── winter: snow in three depths with wind ─────────
// depth 0 far, 1 middle, 2 near; d = phase; kind 1 = a big crystal.
const char *const CRYSTAL[5] = { "#.#.#", ".#o#.", "#o.o#", ".#o#.", "#.#.#" };   // icy arms, a lighter ring, a white centre
const int8_t TIPS[8][2] = { { -2, -2 }, { 0, -2 }, { 2, -2 }, { 2, 0 }, { 2, 2 }, { 0, 2 }, { -2, 2 }, { -2, 0 } };   // where a glint runs round it
inline void winterSpawn(P &p, bool anyY) {
  const float dd = rnd01(); p.depth = dd < .45f ? 0 : dd < .85f ? 1 : 2; p.x = rnd(-8, W + 8); p.y = anyY ? rnd(-4, H) : rnd(-6, -2);
  p.vy = p.depth == 0 ? rnd(2.5f, 4) : p.depth == 1 ? rnd(5, 8) : rnd(9, 13); p.d = rnd(0, 6.3f);
  p.kind = p.depth == 2 && rnd01() < .15f; if (p.kind) p.vy *= .6f;
}
inline bool winterStep(P &p, float dt, float t) {
  static const float PUSH[3] = { 4, 9, 16 };
  p.y += p.vy * dt; p.x += (gust(t) * PUSH[p.depth] + sinf(t * .9f + p.d) * (1 + p.depth)) * dt;
  return !(p.y > H + 4 || p.x < -12 || p.x > W + 12);
}
template <class D> inline void winterDraw(D *d, P &p, float t) {
  if (p.kind) {
    sprite(d, CRYSTAL, p.x, p.y, C3{ 160, 195, 255 }, .85f, false);
    px(d, p.x, p.y, 255, 255, 255, 1);                                   // bright centre
    const float g = t * 2.2f + p.d * 3; const int8_t *tip = TIPS[(int)floorf(g) % 8];
    const float k = sinf((g - floorf(g)) * 3.14159265f);
    px(d, p.x + tip[0], p.y + tip[1], 255, 255, 255, .5f + .5f * k);       // a glint running round the tips
    return;
  }
  if (p.depth == 0) { px(d, p.x, p.y, 150, 170, 210, .5f); return; }
  if (p.depth == 1) { px(d, p.x, p.y, 215, 228, 250, .85f); return; }
  const float tw = fmaxf(0, sinf(t * 3 + p.d * 7) - .85f) / .15f;    // now and then catches the light
  const float aa = .4f + .5f * tw;
  px(d, p.x + 1, p.y, 190, 215, 255, aa); px(d, p.x - 1, p.y, 190, 215, 255, aa);
  px(d, p.x, p.y + 1, 190, 215, 255, aa); px(d, p.x, p.y - 1, 190, 215, 255, aa);
  px(d, p.x, p.y, 255, 255, 255, 1);
}

// ───────── per season ─────────
const float RATE[4]  = { 8, 4.5f, 2.4f, 16 };    // new particles per second
const int   START[4] = { 16, 25, 6, 34 };        // on screen straight after a season change
const int   FLURRY[4] = { 20, 0, 7, 24 };        // with a new block (summer: a firework instead)

inline void spawn(bool anyY, float t) {
  P *p = add(); if (!p) return;
  memset(p, 0, sizeof(P));
  switch (season) {
    case 0: springSpawn(*p, anyY); break;
    case 1: summerSpawn(*p, t); break;
    case 2: autumnSpawn(*p, anyY); break;
    default: winterSpawn(*p, anyY); break;
  }
}

// ───────── API ─────────
inline int seasonForMonth(int month) {   // 1..12, northern hemisphere
  return (month >= 3 && month <= 5) ? 0 : (month >= 6 && month <= 8) ? 1 : (month >= 9 && month <= 11) ? 2 : 3;
}
inline void reset() { n = 0; for (int i = 0; i < START[season]; i++) spawn(true, now); }
inline void setSeason(int s) { s &= 3; if (s == season && started) return; season = s; started = true; reset(); }
inline int getSeason() { return season; }
// A new block: a flurry of the season's particles, or in summer a firework
// (and half the time a second one just after).
inline void flurry() {
  if (season == 1) {
    rocket(now, 0);
    if (rnd01() < .5f) rocket(now, rnd(.5f, .9f));
    return;
  }
  for (int i = 0; i < FLURRY[season]; i++) spawn(false, now);
}

// Moves everything on by the time since the last call (capped at 0.1 s) and draws it.
template <class D> inline void draw(D *d) {
  const uint32_t ms = millis();
  const float dt = lastMs ? fminf(.1f, (ms - lastMs) / 1000.f) : 0; lastMs = ms; now += dt;
  if (!enabled) return;
  if (!started) setSeason(season);
  float k = RATE[season] * dt;
  while (k > 0) { if (rnd01() < k) spawn(false, now); k -= 1; }
  for (int i = n - 1; i >= 0; i--) {
    P &p = parts[i];
    bool alive;
    switch (season) {
      case 0: alive = springStep(p, dt, now); break;
      case 1: alive = summerStep(p, dt, now); break;
      case 2: alive = autumnStep(p, dt, now); break;
      default: alive = winterStep(p, dt, now); break;
    }
    if (!alive) { parts[i] = parts[--n]; continue; }
    switch (season) {
      case 0: springDraw(d, p); break;
      case 1: summerDraw(d, p, now); break;
      case 2: autumnDraw(d, p); break;
      default: winterDraw(d, p, now); break;
    }
  }
}

}  // namespace falling
