// Canavar gözü: piksel bazlı çizim (ekran koruyucu). Donanımdan bağımsız, PC'de test edilebilir.
#pragma once
#include <lvgl.h>

namespace eyer {

constexpr int S = 240;

struct State {
  float lookX = 0, lookY = 0;  // iris merkez kayması (piksel)
  float open = 1;              // göz kapağı açıklığı 0..1
  float pupil = 14;            // dikey yarık göz bebeği genişliği (piksel)
  float anger = 0;             // 0..1 (kanlanmış göz)
  int jitterX = 0, jitterY = 0;  // titreme
};

bool init();  // dokuları hazırlar (PSRAM)
void render(lv_color_t* fb, const State& s);

}  // namespace eyer
