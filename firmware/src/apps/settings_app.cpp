// Ayarlar: Wi-Fi durumu, PC bağlantı türü, pil, parlaklık.
#include "../app.h"
#include "../net.h"
#include "../pclink.h"

namespace {
using namespace ui;

constexpr int PIN_BAT_ADC = 1;  // 200K/100K bölücü -> x3

lv_obj_t* wifiLabel;
lv_obj_t* ipLabel;
lv_obj_t* linkLabel;
lv_obj_t* batArc;
lv_obj_t* batLabel;
lv_obj_t* slider;
float batV = 0;

float readBattery() {
  uint32_t mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_BAT_ADC);
  return mv / 8.0f * 3.0f / 1000.0f;
}

void refresh() {
  // Wi-Fi
  if (!net::configured()) {
    lv_label_set_text(wifiLabel, LV_SYMBOL_WIFI "  Ayarlanmadı");
    lv_label_set_text(ipLabel, "USB ile bağlıyken\ntepsiden ayarla");
  } else if (net::connected()) {
    String t = String(LV_SYMBOL_WIFI "  ") + net::ssid();
    lv_label_set_text(wifiLabel, t.c_str());
    String ip = net::ip() + "  (" + String(net::rssi()) + " dBm)";
    lv_label_set_text(ipLabel, ip.c_str());
  } else {
    String t = String(LV_SYMBOL_WIFI "  ") + net::ssid();
    lv_label_set_text(wifiLabel, t.c_str());
    lv_label_set_text(ipLabel, "Bağlanıyor...");
  }
  lv_obj_set_style_text_color(wifiLabel, lv_color_hex(net::connected() ? COLOR_ACCENT : COLOR_MUTED), 0);

  // PC bağlantısı
  switch (pclink::link()) {
    case pclink::USB: lv_label_set_text(linkLabel, "PC: " LV_SYMBOL_USB " USB"); break;
    case pclink::WIFI: lv_label_set_text(linkLabel, "PC: " LV_SYMBOL_WIFI " Wi-Fi"); break;
    default: lv_label_set_text(linkLabel, "PC: bağlı değil"); break;
  }

  // Pil (USB takılıyken şarj voltajı görünür)
  float v = readBattery();
  batV = batV == 0 ? v : batV * 0.8f + v * 0.2f;
  if (batV < 2.5f) {
    lv_label_set_text(batLabel, "Pil yok");
    lv_arc_set_value(batArc, 0);
  } else {
    int pct = constrain((int)((batV - 3.3f) / (4.15f - 3.3f) * 100), 0, 100);
    lv_arc_set_value(batArc, pct);
    bool charging = batV > 4.18f;
    if (charging) lv_label_set_text_fmt(batLabel, LV_SYMBOL_CHARGE " %d%%", pct);
    else lv_label_set_text_fmt(batLabel, "%d%%", pct);
    uint32_t c = pct < 20 ? COLOR_ERROR : (pct < 40 ? COLOR_WARN : COLOR_ACCENT);
    lv_obj_set_style_arc_color(batArc, lv_color_hex(c), LV_PART_INDICATOR);
  }
}

void onSlider(lv_event_t* e) {
  if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED) setBrightness(lv_slider_get_value(slider));
}

void create(lv_obj_t* page) {
  makeTitle(page, "Ayarlar");

  wifiLabel = lv_label_create(page);
  lv_obj_set_width(wifiLabel, 170);
  lv_label_set_long_mode(wifiLabel, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(wifiLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(wifiLabel, &tr_16, 0);
  lv_obj_align(wifiLabel, LV_ALIGN_CENTER, 0, -72);

  ipLabel = lv_label_create(page);
  lv_obj_set_style_text_align(ipLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(ipLabel, lv_color_hex(COLOR_DIM), 0);
  lv_obj_align(ipLabel, LV_ALIGN_CENTER, 0, -48);

  linkLabel = lv_label_create(page);
  lv_obj_align(linkLabel, LV_ALIGN_CENTER, 0, -18);

  batArc = lv_arc_create(page);
  lv_obj_set_size(batArc, 64, 64);
  lv_obj_align(batArc, LV_ALIGN_CENTER, 0, 24);
  lv_arc_set_rotation(batArc, 135);
  lv_arc_set_bg_angles(batArc, 0, 270);
  lv_arc_set_range(batArc, 0, 100);
  lv_obj_remove_style(batArc, nullptr, LV_PART_KNOB);
  lv_obj_clear_flag(batArc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(batArc, 6, LV_PART_MAIN);
  lv_obj_set_style_arc_width(batArc, 6, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(batArc, lv_color_hex(COLOR_TRACK), LV_PART_MAIN);
  batLabel = lv_label_create(batArc);
  lv_obj_center(batLabel);

  lv_obj_t* bl = lv_label_create(page);
  lv_label_set_text(bl, LV_SYMBOL_IMAGE "  Parlaklık");
  lv_obj_set_style_text_color(bl, lv_color_hex(COLOR_DIM), 0);
  lv_obj_align(bl, LV_ALIGN_CENTER, 0, 66);

  slider = lv_slider_create(page);
  lv_obj_set_size(slider, 140, 8);
  lv_obj_align(slider, LV_ALIGN_CENTER, 0, 88);
  lv_slider_set_range(slider, 10, 255);
  lv_slider_set_value(slider, brightness(), LV_ANIM_OFF);
  lv_obj_set_style_bg_color(slider, lv_color_hex(COLOR_TRACK), LV_PART_MAIN);
  lv_obj_set_style_bg_color(slider, lv_color_hex(COLOR_ACCENT), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(slider, lv_color_white(), LV_PART_KNOB);
  lv_obj_set_ext_click_area(slider, 14);
  attachSwipeGuard(slider);
  lv_obj_add_event_cb(slider, onSlider, LV_EVENT_VALUE_CHANGED, nullptr);

  refresh();
}

void appLoop() {
  static uint32_t last = 0;
  if (millis() - last < 1000) return;
  last = millis();
  refresh();
}

}  // namespace

extern const App SETTINGS_APP = {"Ayarlar", create, nullptr, appLoop};
