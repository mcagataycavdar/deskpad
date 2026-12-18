#include "dice3d.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <utility>

namespace dice3d {

// ------------------------------------------------------------------ temel matematik
static inline Vec3 v3(float x, float y, float z) { return {x, y, z}; }
static inline Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline Vec3 scl(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline Vec3 cross(Vec3 a, Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static inline Vec3 norm(Vec3 a) {
  float l = sqrtf(dot(a, a));
  return l > 1e-6f ? scl(a, 1.0f / l) : a;
}
static inline Vec3 lerp(Vec3 a, Vec3 b, float t) { return add(a, scl(sub(b, a), t)); }

static inline Vec3 apply(const Mat3& M, Vec3 v) {
  const float* m = M.m;
  return {m[0] * v.x + m[1] * v.y + m[2] * v.z, m[3] * v.x + m[4] * v.y + m[5] * v.z,
          m[6] * v.x + m[7] * v.y + m[8] * v.z};
}

Mat3 identity() { return {{1, 0, 0, 0, 1, 0, 0, 0, 1}}; }

Mat3 mul(const Mat3& A, const Mat3& B) {
  Mat3 r;
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++)
      r.m[i * 3 + j] = A.m[i * 3] * B.m[j] + A.m[i * 3 + 1] * B.m[3 + j] + A.m[i * 3 + 2] * B.m[6 + j];
  return r;
}

Mat3 axisAngle(Vec3 a, float ang) {
  a = norm(a);
  float c = cosf(ang), s = sinf(ang), t = 1 - c;
  return {{t * a.x * a.x + c, t * a.x * a.y - s * a.z, t * a.x * a.z + s * a.y,
           t * a.x * a.y + s * a.z, t * a.y * a.y + c, t * a.y * a.z - s * a.x,
           t * a.x * a.z - s * a.y, t * a.y * a.z + s * a.x, t * a.z * a.z + c}};
}

// a vektörünü b'ye döndüren matris (ikisi de birim)
static Mat3 alignVec(Vec3 a, Vec3 b) {
  Vec3 v = cross(a, b);
  float c = dot(a, b);
  if (c < -0.9999f) {  // zıt yön: dik bir eksen etrafında 180°
    Vec3 axis = fabsf(a.x) < 0.9f ? cross(a, v3(1, 0, 0)) : cross(a, v3(0, 1, 0));
    return axisAngle(axis, (float)M_PI);
  }
  float k = 1.0f / (1.0f + c);
  return {{v.x * v.x * k + c, v.x * v.y * k - v.z, v.x * v.z * k + v.y,
           v.y * v.x * k + v.z, v.y * v.y * k + c, v.y * v.z * k - v.x,
           v.z * v.x * k - v.y, v.z * v.y * k + v.x, v.z * v.z * k + c}};
}

// ------------------------------------------------------------------ renkler
struct Col {
  float r, g, b;
};
static inline lv_color_t px(Col c) {
  auto cl = [](float v) { return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v)); };
  return lv_color_make(cl(c.r), cl(c.g), cl(c.b));
}
static inline Col shade(Col base, float k, float spec) {
  return {base.r * k + 255 * spec, base.g * k + 255 * spec, base.b * k + 255 * spec};
}

static const Col FELT = {14, 46, 40};
static const Col FELT_SHADOW = {5, 20, 17};

static const Col D6_BODY = {238, 230, 212};
static const Col D6_PIP = {24, 24, 30};
static const Col D6_ONE = {196, 24, 38};

static const Col D20_BODY = {92, 62, 214};
static const Col D20_FRAME = {44, 26, 128};
static const Col D20_EDGE = {196, 178, 255};
static const Col D20_NUM = {255, 206, 92};

// ------------------------------------------------------------------ tampon ve çizim
static lv_color_t* buf = nullptr;
static int W = 0, H = 0;
static lv_color_t feltPx;

bool begin(int w, int h) {
  W = w;
  H = h;
  size_t bytes = (size_t)w * h * sizeof(lv_color_t);
  buf = (lv_color_t*)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!buf) buf = (lv_color_t*)heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  feltPx = px(FELT);
  if (buf) clear();
  return buf != nullptr;
}

lv_color_t* buffer() { return buf; }

void clear() {
  for (int i = 0, n = W * H; i < n; i++) buf[i] = feltPx;
}

static inline void blend(int x, int y, lv_color_t c, float a) {
  if (x < 0 || y < 0 || x >= W || y >= H || a <= 0) return;
  lv_color_t& p = buf[y * W + x];
  p = lv_color_mix(c, p, (lv_opa_t)(a >= 1 ? 255 : a * 255));
}

// Dışbükey çokgen doldurma, satır uçlarında yatay yumuşatma
static void fillPoly(const float* xs, const float* ys, int n, lv_color_t c) {
  float minY = 1e9f, maxY = -1e9f;
  for (int i = 0; i < n; i++) {
    minY = fminf(minY, ys[i]);
    maxY = fmaxf(maxY, ys[i]);
  }
  int y0 = max(0, (int)ceilf(minY - 0.5f));
  int y1 = min(H - 1, (int)floorf(maxY - 0.5f));
  for (int y = y0; y <= y1; y++) {
    float sy = y + 0.5f, xl = 1e9f, xr = -1e9f;
    for (int i = 0; i < n; i++) {
      int j = (i + 1) % n;
      float ya = ys[i], yb = ys[j];
      if ((sy >= ya && sy < yb) || (sy >= yb && sy < ya)) {
        float x = xs[i] + (sy - ya) / (yb - ya) * (xs[j] - xs[i]);
        xl = fminf(xl, x);
        xr = fmaxf(xr, x);
      }
    }
    if (xl > xr) continue;
    int x0 = (int)ceilf(xl), x1 = (int)floorf(xr) - 1;  // tam kaplanan pikseller
    lv_color_t* row = buf + y * W;
    for (int x = max(0, x0); x <= min(W - 1, x1); x++) row[x] = c;
    blend(x0 - 1, y, c, x0 - xl);       // sol uç kısmi kaplama
    blend(x1 + 1, y, c, xr - (x1 + 1)); // sağ uç kısmi kaplama
  }
}

// Xiaolin Wu yumuşatılmış çizgi
static void wuLine(float x0, float y0, float x1, float y1, lv_color_t c, float alpha) {
  bool steep = fabsf(y1 - y0) > fabsf(x1 - x0);
  if (steep) {
    std::swap(x0, y0);
    std::swap(x1, y1);
  }
  if (x0 > x1) {
    std::swap(x0, x1);
    std::swap(y0, y1);
  }
  float dx = x1 - x0, dy = y1 - y0;
  float g = dx < 1e-4f ? 1 : dy / dx;
  float y = y0 + g * (roundf(x0) - x0);
  for (int x = (int)roundf(x0); x <= (int)roundf(x1); x++) {
    int yi = (int)floorf(y);
    float f = y - yi;
    if (steep) {
      blend(yi, x, c, (1 - f) * alpha);
      blend(yi + 1, x, c, f * alpha);
    } else {
      blend(x, yi, c, (1 - f) * alpha);
      blend(x, yi + 1, c, f * alpha);
    }
    y += g;
  }
}

// ------------------------------------------------------------------ sahne
static const float CAM = 7.0f;                 // kamera uzaklığı (model birimi)
static const Mat3 TILT = axisAngle(v3(1, 0, 0), 0.52f);  // masaya yukarıdan-önden bakış
static const Vec3 LIGHT = norm(v3(-0.32f, -0.45f, 0.84f));
static const Vec3 HALF = norm(add(LIGHT, v3(0, 0, 1)));

struct View {
  Mat3 M;       // TILT * rot
  float cx, cy;
  float size;
};

static View makeView(const Pose& p) {
  View v;
  v.M = mul(TILT, p.rot);
  v.size = p.size * (1.0f + 0.16f * p.lift);
  v.cx = p.cx;
  v.cy = p.cy - p.lift * p.size * 0.6f;
  return v;
}

static inline void project(const View& v, Vec3 q, float& sx, float& sy) {
  float s = CAM / (CAM - q.z);
  sx = v.cx + q.x * v.size * s;
  sy = v.cy + q.y * v.size * s;
}

static inline bool facing(Vec3 nView, Vec3 pView) {
  return dot(nView, sub(v3(0, 0, CAM), pView)) > 0;
}

static inline void lighting(Vec3 n, float& diffuse, float& spec, float specPow) {
  diffuse = 0.40f + 0.62f * fmaxf(0, dot(n, LIGHT));
  spec = powf(fmaxf(0, dot(n, HALF)), specPow);
}

// Model uzayındaki çokgeni (yüz düzleminde) çiz
static void drawModelPoly(const View& v, const Vec3* pts, int n, lv_color_t c) {
  float xs[16], ys[16];
  for (int i = 0; i < n; i++) project(v, apply(v.M, pts[i]), xs[i], ys[i]);
  fillPoly(xs, ys, n, c);
}

static void drawDisc(const View& v, Vec3 center, Vec3 u, Vec3 w, float r, lv_color_t c) {
  Vec3 pts[14];
  for (int i = 0; i < 14; i++) {
    float a = i * (2 * (float)M_PI / 14);
    pts[i] = add(center, add(scl(u, cosf(a) * r), scl(w, sinf(a) * r)));
  }
  drawModelPoly(v, pts, 14, c);
}

void drawShadow(const Pose& p) {
  float k = 1.0f - 0.45f * p.lift;
  float rx = p.size * 1.15f * k, ry = rx * 0.42f;
  float cx = p.cx + p.lift * p.size * 0.35f, cy = p.cy + p.size * 0.62f;
  float xs[20], ys[20];
  for (int i = 0; i < 20; i++) {
    float a = i * (2 * (float)M_PI / 20);
    xs[i] = cx + cosf(a) * rx;
    ys[i] = cy + sinf(a) * ry;
  }
  // havadayken gölge daha açık
  Col c = {FELT_SHADOW.r + (FELT.r - FELT_SHADOW.r) * p.lift * 0.6f,
           FELT_SHADOW.g + (FELT.g - FELT_SHADOW.g) * p.lift * 0.6f,
           FELT_SHADOW.b + (FELT.b - FELT_SHADOW.b) * p.lift * 0.6f};
  fillPoly(xs, ys, 20, px(c));
}

// ------------------------------------------------------------------ D6
static const float CUBE = 0.62f;  // yarım kenar
struct CubeFace {
  Vec3 n, u, w;
  int value;
};
// Karşılıklı yüzler toplamı 7
static const CubeFace CUBE_FACES[6] = {
    {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, 1},  {{0, 0, -1}, {1, 0, 0}, {0, -1, 0}, 6},
    {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, 2},  {{-1, 0, 0}, {0, -1, 0}, {0, 0, 1}, 5},
    {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}, 3},  {{0, -1, 0}, {0, 0, -1}, {1, 0, 0}, 4},
};
static const uint16_t PIP_MASK[7] = {0, 0b000010000, 0b100000001, 0b100010001,
                                    0b101000101, 0b101010101, 0b101101101};

static void drawD6(const View& v) {
  for (const CubeFace& f : CUBE_FACES) {
    Vec3 nV = apply(v.M, f.n);
    Vec3 c = scl(f.n, CUBE);
    if (!facing(nV, apply(v.M, c))) continue;

    float diff, spec;
    lighting(nV, diff, spec, 28);
    Vec3 u = scl(f.u, CUBE), w = scl(f.w, CUBE);
    Vec3 quad[4] = {sub(sub(c, u), w), sub(add(c, u), w), add(add(c, u), w), add(sub(c, u), w)};

    // Kenar pahı: önce koyu dış çerçeve, sonra içe çekilmiş açık yüz
    drawModelPoly(v, quad, 4, px(shade(D6_BODY, diff * 0.70f, spec * 0.15f)));
    Vec3 inner[4];
    for (int i = 0; i < 4; i++) inner[i] = lerp(c, quad[i], 0.86f);
    drawModelPoly(v, inner, 4, px(shade(D6_BODY, diff, spec * 0.35f)));

    // Noktalar (3x3 ızgara)
    uint16_t mask = PIP_MASK[f.value];
    bool one = f.value == 1;
    lv_color_t pipC = px(shade(one ? D6_ONE : D6_PIP, 0.55f + 0.45f * diff, 0));
    for (int i = 0; i < 9; i++) {
      if (!(mask & (1 << (8 - i)))) continue;
      float gx = (i % 3 - 1) * 0.50f, gy = (i / 3 - 1) * 0.50f;
      Vec3 pc = add(add(scl(f.n, CUBE * 1.002f), scl(u, gx)), scl(w, gy));
      drawDisc(v, pc, f.u, f.w, CUBE * (one ? 0.26f : 0.165f), pipC);
    }

    // Yumuşatılmış kenarlar
    float xs[4], ys[4];
    for (int i = 0; i < 4; i++) project(v, apply(v.M, quad[i]), xs[i], ys[i]);
    lv_color_t ec = px(shade(D6_BODY, diff * 0.55f, 0));
    for (int i = 0; i < 4; i++) wuLine(xs[i], ys[i], xs[(i + 1) % 4], ys[(i + 1) % 4], ec, 0.9f);
  }
}

// ------------------------------------------------------------------ D20
struct TriFace {
  uint8_t a, b, c;
  Vec3 n, up;
  int value;
};
static Vec3 icoV[12];
static TriFace icoF[20];
static bool icoReady = false;

static void buildIcosahedron() {
  const float p = 1.6180339f;
  const float raw[12][3] = {{0, 1, p}, {0, -1, p}, {0, 1, -p}, {0, -1, -p}, {1, p, 0}, {-1, p, 0},
                            {1, -p, 0}, {-1, -p, 0}, {p, 0, 1}, {-p, 0, 1}, {p, 0, -1}, {-p, 0, -1}};
  for (int i = 0; i < 12; i++) icoV[i] = norm(v3(raw[i][0], raw[i][1], raw[i][2]));
  float edge2 = 0;
  {
    Vec3 d = sub(icoV[0], icoV[1]);
    edge2 = dot(d, d);
  }
  auto isEdge = [&](int i, int j) {
    Vec3 d = sub(icoV[i], icoV[j]);
    return fabsf(dot(d, d) - edge2) < 0.01f;
  };
  int n = 0;
  for (int i = 0; i < 12; i++)
    for (int j = i + 1; j < 12; j++)
      for (int k = j + 1; k < 12; k++)
        if (n < 20 && isEdge(i, j) && isEdge(j, k) && isEdge(i, k)) {
          Vec3 cen = scl(add(add(icoV[i], icoV[j]), icoV[k]), 1.0f / 3);
          icoF[n] = {(uint8_t)i, (uint8_t)j, (uint8_t)k, norm(cen), norm(sub(icoV[i], cen)), 0};
          n++;
        }
  // Karşılıklı yüzler toplamı 21
  int next = 1;
  for (int i = 0; i < 20; i++) {
    if (icoF[i].value) continue;
    icoF[i].value = next;
    for (int j = 0; j < 20; j++)
      if (!icoF[j].value && dot(icoF[i].n, icoF[j].n) < -0.99f) icoF[j].value = 21 - next;
    next++;
  }
  icoReady = true;
}

// 7 parçalı rakam: segment uç noktaları (x 0..1, y 0..2)
static const float SEG[7][4] = {{0, 0, 1, 0}, {1, 0, 1, 1}, {1, 1, 1, 2}, {0, 2, 1, 2},
                                {0, 1, 0, 2}, {0, 0, 0, 1}, {0, 1, 1, 1}};
static const uint8_t DIGIT[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

static void drawNumber(const View& v, const TriFace& f, lv_color_t c) {
  Vec3 n = f.n, up = f.up;
  Vec3 right = cross(n, up);
  Vec3 down = scl(up, -1);
  Vec3 center = add(scl(n, 0.7947f * 1.003f), scl(up, -0.02f));  // yüz düzlemi (iç yarıçap ≈ 0.795)

  const float h = 0.34f;       // rakam yüksekliği
  const float dw = h * 0.42f;  // rakam genişliği
  const float gap = h * 0.16f;
  const float th = h * 0.14f;  // çizgi kalınlığı

  int digits[2], nd = 0;
  if (f.value >= 10) digits[nd++] = f.value / 10;
  digits[nd++] = f.value % 10;
  float total = nd * dw + (nd - 1) * gap;

  for (int d = 0; d < nd; d++) {
    float ox = -total / 2 + d * (dw + gap);
    uint8_t segs = DIGIT[digits[d]];
    for (int s = 0; s < 7; s++) {
      if (!(segs & (1 << s))) continue;
      auto P = [&](float gx, float gy) {
        return add(center, add(scl(right, ox + gx * dw), scl(down, (gy - 1) * h / 2)));
      };
      Vec3 a = P(SEG[s][0], SEG[s][1]), b = P(SEG[s][2], SEG[s][3]);
      Vec3 dir = norm(sub(b, a));
      Vec3 side = scl(cross(n, dir), th / 2);
      Vec3 ext = scl(dir, th / 2);
      Vec3 q[4] = {sub(sub(a, ext), side), sub(add(b, ext), side), add(add(b, ext), side),
                   add(sub(a, ext), side)};
      drawModelPoly(v, q, 4, c);
    }
  }
  // 6 ve 9'u ayırt etmek için alt çizgi
  if (f.value == 6 || f.value == 9) {
    float y = h / 2 + th * 1.6f;
    Vec3 a = add(center, add(scl(right, -dw / 2), scl(down, y)));
    Vec3 b = add(center, add(scl(right, dw / 2), scl(down, y)));
    Vec3 side = scl(down, th / 3);
    Vec3 q[4] = {sub(a, side), sub(b, side), add(b, side), add(a, side)};
    drawModelPoly(v, q, 4, c);
  }
}

static void drawD20(const View& v) {
  if (!icoReady) buildIcosahedron();
  for (const TriFace& f : icoF) {
    Vec3 nV = apply(v.M, f.n);
    Vec3 cen = scl(f.n, 0.7947f);
    if (!facing(nV, apply(v.M, cen))) continue;

    float diff, spec;
    lighting(nV, diff, spec, 18);
    Vec3 tri[3] = {icoV[f.a], icoV[f.b], icoV[f.c]};

    // Mücevher görünümü: koyu çerçeve + içte parlak faset
    drawModelPoly(v, tri, 3, px(shade(D20_FRAME, 0.6f + 0.5f * diff, spec * 0.25f)));
    Vec3 inner[3];
    for (int i = 0; i < 3; i++) inner[i] = lerp(cen, tri[i], 0.84f);
    drawModelPoly(v, inner, 3, px(shade(D20_BODY, diff, spec * 0.75f)));

    // Sayı sadece kameraya yeterince dönük yüzlerde okunur
    if (nV.z > 0.25f) drawNumber(v, f, px(shade(D20_NUM, 0.55f + 0.5f * diff, spec * 0.2f)));

    float xs[3], ys[3];
    for (int i = 0; i < 3; i++) project(v, apply(v.M, tri[i]), xs[i], ys[i]);
    lv_color_t ec = px(shade(D20_EDGE, 0.5f + 0.5f * diff, spec * 0.5f));
    for (int i = 0; i < 3; i++) wuLine(xs[i], ys[i], xs[(i + 1) % 3], ys[(i + 1) % 3], ec, 0.55f);
  }
}

void drawDie(Kind k, const Pose& p) {
  View v = makeView(p);
  if (k == D6) drawD6(v);
  else drawD20(v);
}

static Mat3 transpose(const Mat3& a) {
  return {{a.m[0], a.m[3], a.m[6], a.m[1], a.m[4], a.m[7], a.m[2], a.m[5], a.m[8]}};
}

Mat3 restingRotation(Kind k, int value, float jitter) {
  Vec3 n = v3(0, 0, 1), up = v3(0, -1, 0);
  if (k == D6) {
    for (const CubeFace& f : CUBE_FACES)
      if (f.value == value) {
        n = f.n;
        up = scl(f.w, -1);
      }
  } else {
    if (!icoReady) buildIcosahedron();
    for (const TriFace& f : icoF)
      if (f.value == value) {
        n = f.n;
        up = f.up;
      }
  }
  // Görünüm uzayında: sonuç yüzü kameraya (hafif aşağı eğik) baksın, yazısı dik dursun
  Vec3 d = norm(v3(0, k == D6 ? 0.55f : 0.22f, 1));
  Mat3 A = alignVec(n, d);
  Vec3 cur = apply(A, up);
  Vec3 want = norm(sub(v3(0, -1, 0), scl(d, dot(v3(0, -1, 0), d))));
  float ang = atan2f(dot(cross(cur, want), d), dot(cur, want));
  Mat3 view = mul(axisAngle(d, ang + jitter), A);
  return mul(transpose(TILT), view);  // çizimde TILT tekrar uygulanıyor
}

}  // namespace dice3d
