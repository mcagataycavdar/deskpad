// Hücresel kum / su simülasyonu (donanımdan bağımsız, PC'de de test edilebilir).
#pragma once
#include <stdint.h>

namespace sand {

constexpr int G = 120;  // ızgara (her hücre ekranda 2x2 piksel)

enum Cell : uint8_t {
  EMPTY = 0,
  WALL = 1,   // görünmez sınır
  GLASS = 2,  // görünen cam çerçeve
  SAND = 0x10,   // 0x10..0x13 renk tonları
  WATER = 0x20,  // 0x20..0x23
};

inline bool isGrain(uint8_t c) { return c >= SAND; }
inline bool isWater(uint8_t c) { return (c & 0xF0) == WATER; }

enum Mode { HOURGLASS = 0, FREE_SAND, WATER_MODE, MODE_COUNT };

extern uint8_t grid[G * G];

void setup(Mode mode, uint32_t hourglassSeconds);
// gx, gy: ekran düzleminde yerçekimi (g). Küçükse "aşağı" varsayılır.
void step(float gx, float gy, float dtSec);

// Kum saati: kaynak hazne (yerçekimine göre üstteki) tane sayısı ve kalan süre
int sourceCount();
float remainingSeconds();
bool hourglassDone();

}  // namespace sand
