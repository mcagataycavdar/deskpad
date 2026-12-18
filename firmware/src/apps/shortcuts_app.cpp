// Kısayollar: çember üzerinde 8 buton. Etiketleri ve ne yapacakları
// PC'deki shortcuts.json dosyasından gelir.
#include "../app.h"
#include "../pclink.h"

namespace {
using namespace ui;

constexpr int COUNT = 8;
constexpr int RADIUS = 80;
constexpr int BTN = 46;

lv_obj_t* buttons[COUNT];
lv_obj_t* labels[COUNT];
String names[COUNT];
lv_obj_t* centerLabel;
lv_obj_t* hintLabel;
uint32_t feedbackUntil = 0;

void showCenter(const char* text, uint32_t color) {
  lv_label_set_text(centerLabel, text);
  lv_obj_set_style_text_color(centerLabel, lv_color_hex(color), 0);
}

void onClick(lv_event_t* e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  pclink::send("SCRUN", String(i));
  showCenter(names[i].length() ? names[i].c_str() : "...", COLOR_ACCENT);
  feedbackUntil = millis() + 1500;
}

void create(lv_obj_t* page) {
  for (int i = 0; i < COUNT; i++) {
    float a = (-90.0f + i * 45.0f) * 3.14159f / 180.0f;
    lv_obj_t* b = lv_btn_create(page);
    lv_obj_set_size(b, BTN, BTN);
    lv_obj_align(b, LV_ALIGN_CENTER, (lv_coord_t)(cosf(a) * RADIUS), (lv_coord_t)(sinf(a) * RADIUS));
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(COLOR_TRACK), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(COLOR_ACCENT), LV_STATE_PRESSED);
    lv_obj_add_event_cb(b, onClick, LV_EVENT_CLICKED, (void*)(intptr_t)i);
    lv_obj_add_flag(b, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t* l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &tr_16, 0);
    lv_label_set_text(l, "");
    lv_obj_center(l);

    buttons[i] = b;
    labels[i] = l;
  }

  centerLabel = lv_label_create(page);
  lv_obj_set_width(centerLabel, 96);
  lv_label_set_long_mode(centerLabel, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(centerLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(centerLabel, &tr_16, 0);
  lv_obj_align(centerLabel, LV_ALIGN_CENTER, 0, -6);
  showCenter("Kısayollar", 0xFFFFFF);

  hintLabel = lv_label_create(page);
  lv_obj_set_style_text_color(hintLabel, lv_color_hex(COLOR_MUTED), 0);
  lv_label_set_text(hintLabel, "PC bekleniyor");
  lv_obj_align(hintLabel, LV_ALIGN_CENTER, 0, 18);
}

void onMessage(const String& key, const String& value) {
  if (key != "SC") return;
  if (value == "CLEAR") {
    for (int i = 0; i < COUNT; i++) lv_obj_add_flag(buttons[i], LV_OBJ_FLAG_HIDDEN);
    return;
  }
  String p[3];  // index|etiket|isim
  if (ui::split(value, '|', p, 3) < 3) return;
  int i = p[0].toInt();
  if (i < 0 || i >= COUNT) return;
  lv_label_set_text(labels[i], p[1].c_str());
  names[i] = p[2];
  lv_obj_clear_flag(buttons[i], LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(hintLabel, "");
}

void appLoop() {
  if (feedbackUntil && millis() > feedbackUntil) {
    feedbackUntil = 0;
    showCenter("Kısayollar", 0xFFFFFF);
  }
}

}  // namespace

extern const App SHORTCUTS_APP = {"Kısayollar", create, onMessage, appLoop};
