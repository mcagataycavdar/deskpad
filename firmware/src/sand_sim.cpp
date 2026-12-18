#include "sand_sim.h"

#include <math.h>
#include <string.h>

namespace sand {

uint8_t grid[G * G];
static uint8_t moved[G * G];

static Mode mode = HOURGLASS;
static uint32_t rng = 0x12345678;
static inline uint32_t rnd() {  // xorshift
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  return rng;
}

static const int8_t DX[8] = {1, 1, 0, -1, -1, -1, 0, 1};
static const int8_t DY[8] = {0, 1, 1, 1, 0, -1, -1, -1};

// ---- kum saati geometrisi
static constexpr int CX = 60;
static constexpr int NECK_Y = 60;
static float flowRate = 1.0f;  // tane / saniye (geçit)
static float tokens = 0;
static int totalGrains = 0;
static int gravitySign = 1;    // +1: aşağı akıyor, -1: yukarı

static bool insideHourglass(int x, int y) {
  float dx = x - CX + 0.5f;
  // üst ve alt hazneler: elips
  auto inEllipse = [&](float cy) {
    float ex = dx / 27.0f, ey = (y + 0.5f - cy) / 25.0f;
    return ex * ex + ey * ey <= 1.0f;
  };
  if (inEllipse(34) || inEllipse(86)) return true;
  // boğaz: tek hücre genişliğinde kanal
  if (y >= 56 && y <= 64 && x == CX) return true;
  return false;
}

static bool insideCircle(int x, int y) {
  float dx = x - 59.5f, dy = y - 59.5f;
  return dx * dx + dy * dy <= 57.0f * 57.0f;
}

static inline bool isNeck(int x, int y) { return x == CX && y >= 57 && y <= 63; }

void setup(Mode m, uint32_t hourglassSeconds) {
  mode = m;
  memset(grid, EMPTY, sizeof(grid));
  totalGrains = 0;
  tokens = 0;
  for (int y = 0; y < G; y++) {
    for (int x = 0; x < G; x++) {
      bool in = (m == HOURGLASS) ? insideHourglass(x, y) : insideCircle(x, y);
      uint8_t& c = grid[y * G + x];
      if (!in) {
        c = WALL;
        continue;
      }
      bool fill = (m == HOURGLASS) ? (y >= 22 && y < 60) : (y > 72);
      if (fill) {
        c = (m == WATER_MODE ? WATER : SAND) | (rnd() & 3);
        totalGrains++;
      }
    }
  }
  // Görünen cam: içeriye komşu duvar hücreleri
  for (int y = 1; y < G - 1; y++)
    for (int x = 1; x < G - 1; x++) {
      if (grid[y * G + x] != WALL) continue;
      for (int k = 0; k < 8; k += 2) {
        uint8_t n = grid[(y + DY[k]) * G + x + DX[k]];
        if (n != WALL && n != GLASS) {
          grid[y * G + x] = GLASS;
          break;
        }
      }
    }
  flowRate = hourglassSeconds > 0 ? (float)totalGrains / hourglassSeconds : 1;
}

static inline bool tryMove(int x, int y, int d, bool gated) {
  int nx = x + DX[d], ny = y + DY[d];
  if (nx < 0 || ny < 0 || nx >= G || ny >= G) return false;
  uint8_t& t = grid[ny * G + nx];
  if (t != EMPTY || moved[ny * G + nx]) return false;  // bu adımda boşalan hücre bir sonraki adıma kadar dolmaz
  // Kum saati: boğaza giriş jetonla (sabit akış hızı = zamanlayıcı)
  if (gated && isNeck(nx, ny) && !isNeck(x, y)) {
    if (tokens < 1) return false;
    tokens -= 1;
  }
  t = grid[y * G + x];
  grid[y * G + x] = EMPTY;
  moved[ny * G + nx] = 1;
  if (gated) moved[y * G + x] = 1;  // kum saati: boşluk yukarı ışınlanmasın -> gerçekçi huni
  return true;
}

void step(float gx, float gy, float dt) {
  float mag = sqrtf(gx * gx + gy * gy);
  if (mag < 0.25f) {  // masada düz: ekranın altı "aşağı"
    gx = 0;
    gy = 1;
  }
  gravitySign = gy >= 0 ? 1 : -1;
  if (mode == HOURGLASS) {
    tokens += flowRate * dt;
    if (tokens > 3) tokens = 3;
  }

  // Yerçekimi açısını 8 yöne böl; aradaki açılar için olasılıkla karıştır
  float a = atan2f(gy, gx) / (float)(M_PI / 4);
  if (a < 0) a += 8;
  int base = (int)a;
  float frac = a - base;
  uint32_t fracThr = (uint32_t)(frac * 65535);
  int primaryDir = (base + (frac > 0.5f ? 1 : 0)) & 7;

  memset(moved, 0, sizeof(moved));
  int sx = DX[primaryDir], sy = DY[primaryDir];
  // Yerçekimi yönünde en uçtaki taneden başla (her tane adım başına bir kez hareket etsin)
  bool flipX = sx > 0 || (sx == 0 && (rnd() & 1));
  int y0 = sy > 0 ? G - 1 : 0, y1 = sy > 0 ? -1 : G, ys = sy > 0 ? -1 : 1;
  int x0 = flipX ? G - 1 : 0, x1 = flipX ? -1 : G, xs = flipX ? -1 : 1;
  bool gated = mode == HOURGLASS;
  bool water = mode == WATER_MODE;

  for (int y = y0; y != y1; y += ys) {
    for (int x = x0; x != x1; x += xs) {
      int i = y * G + x;
      if (!isGrain(grid[i]) || moved[i]) continue;
      uint32_t r = rnd();
      int d = (base + (((r & 0xFFFF) < fracThr) ? 1 : 0)) & 7;
      if (tryMove(x, y, d, gated)) continue;
      int s = (r >> 16) & 1 ? 1 : -1;
      if (tryMove(x, y, (d + s) & 7, gated)) continue;
      if (tryMove(x, y, (d - s) & 7, gated)) continue;
      if (water) {  // su yana yayılır
        if (tryMove(x, y, (d + 2 * s) & 7, gated)) continue;
        tryMove(x, y, (d - 2 * s) & 7, gated);
      }
    }
  }
}

int sourceCount() {
  int n = 0;
  int yFrom = gravitySign > 0 ? 0 : NECK_Y + 4, yTo = gravitySign > 0 ? NECK_Y - 4 : G;
  for (int y = yFrom; y < yTo; y++)
    for (int x = 0; x < G; x++)
      if (isGrain(grid[y * G + x])) n++;
  return n;
}

float remainingSeconds() { return flowRate > 0 ? sourceCount() / flowRate : 0; }

bool hourglassDone() { return mode == HOURGLASS && sourceCount() == 0; }

}  // namespace sand
