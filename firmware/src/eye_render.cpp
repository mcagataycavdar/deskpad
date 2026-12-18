#include "eye_render.h"

#include <esp_heap_caps.h>
#include <math.h>
#include <string.h>

namespace eyer {

static constexpr int IR = 60;        // iris yarıçapı
static constexpr int IT = IR * 2;    // iris doku boyutu
static constexpr float CX = 119.5f, CY = 116.0f;

static lv_color_t* scleraN = nullptr;  // normal
static lv_color_t* scleraA = nullptr;  // kanlanmış
static lv_color_t* irisTex = nullptr;

static uint32_t rngState = 0xC0FFEE11;
static inline uint32_t rnd() {
  rngState ^= rngState << 13;
  rngState ^= rngState >> 17;
  rngState ^= rngState << 5;
  return rngState;
}
static inline float frnd() { return (rnd() & 0xFFFF) / 65535.0f; }

static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline lv_color_t rgb(float r, float g, float b) {
  return lv_color_make((uint8_t)clampf(r, 0, 255), (uint8_t)clampf(g, 0, 255), (uint8_t)clampf(b, 0, 255));
}
static inline lv_color_t darken(lv_color_t c, float k) {  // k: 0 = aynı, 1 = siyah
  return lv_color_mix(lv_color_black(), c, (lv_opa_t)(clampf(k, 0, 1) * 255));
}

static void* alloc(size_t n) {
  void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

// ---------------------------------------------------------------- sklera (göz akı) + damarlar
static void blendPx(lv_color_t* buf, int x, int y, lv_color_t c, float a) {
  if (x < 0 || y < 0 || x >= S || y >= S || a <= 0) return;
  lv_color_t& p = buf[y * S + x];
  p = lv_color_mix(c, p, (lv_opa_t)(clampf(a, 0, 1) * 255));
}

static void vein(lv_color_t* buf, float x, float y, float ang, int len, float alpha, float width, int depth) {
  lv_color_t c = rgb(165, 22, 30);
  for (int i = 0; i < len; i++) {
    ang += (frnd() - 0.5f) * 0.5f;
    x += cosf(ang);
    y += sinf(ang);
    float fade = alpha * (1.0f - (float)i / len);
    blendPx(buf, (int)x, (int)y, c, fade);
    if (width > 1.2f) {
      blendPx(buf, (int)x + 1, (int)y, c, fade * 0.6f);
      blendPx(buf, (int)x, (int)y + 1, c, fade * 0.6f);
    }
    if (depth < 2 && frnd() < 0.035f)
      vein(buf, x, y, ang + (frnd() < 0.5f ? 0.7f : -0.7f), len / 2, fade * 0.9f, width * 0.6f, depth + 1);
  }
}

static void buildSclera(lv_color_t* buf, int veins, float veinAlpha, float redTint) {
  for (int y = 0; y < S; y++)
    for (int x = 0; x < S; x++) {
      float dx = x - CX, dy = y - CY;
      float r = sqrtf(dx * dx + dy * dy) / 122.0f;
      float shade = 1.0f - 0.55f * powf(r, 2.2f);       // küresel gölgelenme
      float pink = powf(r, 3) * (40 + redTint * 60);     // kenarlara doğru kızarma
      buf[y * S + x] = rgb((232 + pink * 0.4f) * shade, (222 - pink * 0.6f - redTint * 25) * shade,
                           (200 - pink * 0.6f - redTint * 30) * shade);
    }
  for (int i = 0; i < veins; i++) {
    float a = frnd() * 6.2832f;
    float sx = CX + cosf(a) * 121, sy = CY + sinf(a) * 121;
    vein(buf, sx, sy, a + 3.1416f + (frnd() - 0.5f) * 0.6f, 45 + (int)(frnd() * 50), veinAlpha, 2.0f, 0);
  }
}

// ---------------------------------------------------------------- iris dokusu
static void buildIris() {
  for (int y = 0; y < IT; y++)
    for (int x = 0; x < IT; x++) {
      float dx = x - IR + 0.5f, dy = y - IR + 0.5f;
      float r = sqrtf(dx * dx + dy * dy) / IR;
      float th = atan2f(dy, dx);
      if (r > 1.0f) {
        irisTex[y * IT + x] = lv_color_black();
        continue;
      }
      // lifler
      float f = 0.5f + 0.25f * sinf(th * 37 + sinf(th * 5) * 2 + r * 7) + 0.15f * sinf(th * 91 + r * 17) +
                0.10f * sinf(th * 13 - r * 9);
      f = clampf(f, 0, 1);
      // renk geçişi: altın merkez -> turuncu -> koyu kızıl
      float R, G, B;
      if (r < 0.45f) {
        float k = r / 0.45f;
        R = 255;
        G = 220 - 90 * k;
        B = 110 - 80 * k;
      } else {
        float k = (r - 0.45f) / 0.55f;
        R = 240 - 110 * k;
        G = 130 - 105 * k;
        B = 30 - 15 * k;
      }
      float light = 0.55f + 0.6f * f;
      // limbal halka (dış kenar koyu)
      float limbal = clampf((r - 0.82f) / 0.18f, 0, 1);
      light *= 1.0f - 0.85f * limbal * limbal;
      // göz bebeği etrafında parlama
      light *= 1.0f + 0.35f * clampf(1.0f - r / 0.3f, 0, 1);
      irisTex[y * IT + x] = rgb(R * light, G * light, B * light);
    }
}

bool init() {
  size_t n = S * S * sizeof(lv_color_t);
  scleraN = (lv_color_t*)alloc(n);
  scleraA = (lv_color_t*)alloc(n);
  irisTex = (lv_color_t*)alloc(IT * IT * sizeof(lv_color_t));
  if (!scleraN || !scleraA || !irisTex) return false;
  rngState = 0xC0FFEE11;
  buildSclera(scleraN, 16, 0.55f, 0);
  rngState = 0xC0FFEE11;  // aynı damarlar + fazlası
  buildSclera(scleraA, 16, 0.85f, 1);
  for (int i = 0; i < 22; i++) {
    float a = frnd() * 6.2832f;
    vein(scleraA, CX + cosf(a) * 121, CY + sinf(a) * 121, a + 3.1416f, 60 + (int)(frnd() * 40), 0.8f, 2.0f, 0);
  }
  buildIris();
  return true;
}

// ---------------------------------------------------------------- kare çizimi
void render(lv_color_t* fb, const State& s) {
  const lv_color_t* src = s.anger > 0.5f ? scleraA : scleraN;
  const int jx = s.jitterX, jy = s.jitterY;

  // 1) sklera (titreme ofsetiyle)
  for (int y = 0; y < S; y++) {
    int sy = y - jy;
    lv_color_t* row = fb + y * S;
    if (sy < 0 || sy >= S) {
      for (int x = 0; x < S; x++) row[x] = lv_color_black();
      continue;
    }
    const lv_color_t* srow = src + sy * S;
    if (jx >= 0) {
      for (int x = 0; x < jx && x < S; x++) row[x] = lv_color_black();
      memcpy(row + jx, srow, (S - jx) * sizeof(lv_color_t));
    } else {
      memcpy(row, srow - jx, (S + jx) * sizeof(lv_color_t));
      for (int x = S + jx; x < S; x++) row[x] = lv_color_black();
    }
  }

  // 2) iris (küre üzerinde: kenara bakınca basıklaşır)
  float cx = CX + s.lookX + jx, cy = CY + s.lookY + jy;
  float sxk = 1.0f - 0.32f * fabsf(s.lookX) / 60.0f;
  float syk = 1.0f - 0.32f * fabsf(s.lookY) / 60.0f;
  float edgeDark = 0.25f * clampf(sqrtf(s.lookX * s.lookX + s.lookY * s.lookY) / 60.0f, 0, 1);
  float pw = s.pupil * 0.5f;
  int x0 = (int)(cx - IR * sxk) - 1, x1 = (int)(cx + IR * sxk) + 1;
  int y0 = (int)(cy - IR * syk) - 1, y1 = (int)(cy + IR * syk) + 1;
  for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < S; y++) {
    float v = (y + 0.5f - cy) / syk;
    for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < S; x++) {
      float u = (x + 0.5f - cx) / sxk;
      float d = sqrtf(u * u + v * v);
      if (d > IR + 1) continue;
      lv_color_t c;
      // dikey yarık göz bebeği
      float vn = v / (IR * 0.94f);
      float half = vn * vn < 1 ? pw * sqrtf(1 - vn * vn) : -1;
      float edge = fabsf(u) - half;
      if (edge < 0) c = lv_color_black();
      else {
        int tx = (int)(u + IR), ty = (int)(v + IR);
        tx = tx < 0 ? 0 : (tx >= IT ? IT - 1 : tx);
        ty = ty < 0 ? 0 : (ty >= IT ? IT - 1 : ty);
        c = irisTex[ty * IT + tx];
        if (edge < 2.5f) c = lv_color_mix(rgb(60, 0, 0), c, (lv_opa_t)((1 - edge / 2.5f) * 200));  // bebek kenarı kızıl
        if (s.anger > 0) c = lv_color_mix(rgb(255, 40, 20), c, (lv_opa_t)(s.anger * 70));
        if (edgeDark > 0) c = darken(c, edgeDark);
      }
      lv_color_t& p = fb[y * S + x];
      float a = clampf(IR + 0.5f - d, 0, 1);  // kenar yumuşatma
      p = a >= 1 ? c : lv_color_mix(c, p, (lv_opa_t)(a * 255));
    }
  }

  // 3) kornea yansıması (ışık sabit -> ekranda sabit)
  auto glint = [&](float gx, float gy, float rx, float ry, float alpha) {
    for (int y = (int)(gy - ry); y <= (int)(gy + ry); y++)
      for (int x = (int)(gx - rx); x <= (int)(gx + rx); x++) {
        float ex = (x - gx) / rx, ey = (y - gy) / ry;
        float d = ex * ex + ey * ey;
        if (d < 1) blendPx(fb, x + jx, y + jy, lv_color_white(), alpha * (1 - d * d));
      }
  };
  glint(CX - 34, CY - 40, 16, 10, 0.85f);
  glint(CX - 12, CY - 50, 5, 4, 0.9f);
  glint(CX + 40, CY + 30, 22, 8, 0.12f);

  // 4) göz kapakları (badem şekli) + gölge + kırışıklar
  const float W = 128, H_TOP = 100, H_BOT = 82, CYL = CY + 2;
  float open = clampf(s.open, 0, 1);
  lv_color_t lidEdge = rgb(28, 6, 16);
  for (int x = 0; x < S; x++) {
    float dx = (x - CX - jx) / W;
    float k = 1 - dx * dx;
    if (k < 0) k = 0;
    int top = (int)(CYL + jy - H_TOP * open * k);
    int bot = (int)(CYL + jy + H_BOT * open * k);
    if (top < 0) top = 0;
    if (bot > S) bot = S;
    // üst kapak
    for (int y = 0; y < top && y < S; y++) {
      float t = (float)(top - y) / 60.0f;  // kenardan uzaklık
      float wr = 0.5f + 0.5f * sinf((top - y) * 0.42f + dx * 3);  // kırışık dokusu
      float bright = clampf(1.0f - t * 0.8f, 0.25f, 1) * (0.85f + 0.15f * wr);
      fb[y * S + x] = rgb(110 * bright, 38 * bright, 62 * bright);
    }
    // alt kapak
    for (int y = bot < 0 ? 0 : bot; y < S; y++) {
      float t = (float)(y - bot) / 50.0f;
      float bright = clampf(1.0f - t * 0.9f, 0.2f, 1);
      fb[y * S + x] = rgb(98 * bright, 32 * bright, 55 * bright);
    }
    // kapak kenarı ve göze düşen gölge
    for (int i = 0; i < 2; i++) {
      if (top - 1 - i >= 0 && top - 1 - i < S) fb[(top - 1 - i) * S + x] = lidEdge;
      if (bot + i >= 0 && bot + i < S) fb[(bot + i) * S + x] = lidEdge;
    }
    for (int i = 0; i < 14; i++) {
      int y = top + i;
      if (y >= 0 && y < bot && y < S) fb[y * S + x] = darken(fb[y * S + x], 0.6f * (1 - i / 14.0f));
    }
    for (int i = 0; i < 6; i++) {
      int y = bot - 1 - i;
      if (y >= top && y >= 0 && y < S) fb[y * S + x] = darken(fb[y * S + x], 0.4f * (1 - i / 6.0f));
    }
  }
}

}  // namespace eyer
