// Her "uygulama" (Medya, Mikser, Zar, ...) ekranda yatay kaydırılan bir sayfadır.
// Yeni uygulama eklemek için: apps/ altına bir .cpp yaz, App nesnesi tanımla,
// main.cpp'deki APPS listesine ekle.
#pragma once
#include <Arduino.h>
#include <lvgl.h>

LV_FONT_DECLARE(tr_14);
LV_FONT_DECLARE(tr_16);
LV_FONT_DECLARE(tr_20);

struct App {
  const char* name;
  void (*create)(lv_obj_t* page);                                // arayüzü kur
  void (*onMessage)(const String& key, const String& value);     // PC'den mesaj (nullptr olabilir)
  void (*onLoop)();                                              // her döngüde (nullptr olabilir)
};

namespace ui {
constexpr uint32_t COLOR_ACCENT = 0x2EC4B6;
constexpr uint32_t COLOR_MUTED = 0x6B7280;
constexpr uint32_t COLOR_TRACK = 0x1F2933;
constexpr uint32_t COLOR_DIM = 0x9AA5B1;
constexpr uint32_t COLOR_ERROR = 0xE63946;
constexpr uint32_t COLOR_WARN = 0xF4A261;

// Bir kontrolü sürüklerken (ses halkası, kaydırıcı) sayfa kaydırmayı geçici kapatır.
void setSwipeEnabled(bool enabled);
// obj basılıyken sayfa kaydırmayı otomatik kapatır.
void attachSwipeGuard(lv_obj_t* obj);

bool isActivePage(lv_obj_t* page);
bool overlayActive();  // ekran koruyucu açık mı (sayfalar boşuna çizim yapmasın)
int brightness();
void setBrightness(int level);  // 10-255, kalıcı
void showPage(lv_obj_t* page);

// Sayfanın üstüne küçük başlık
lv_obj_t* makeTitle(lv_obj_t* page, const char* text);

// "a|b|c" gibi bir metni parçalara böler, en fazla max parça
int split(const String& s, char sep, String* out, int max);
}  // namespace ui
