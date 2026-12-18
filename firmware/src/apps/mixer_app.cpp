// Mikser: üstte ses çıkış cihazı (dokun = sıradakine geç),
// altta ses çalan her uygulama için ayrı kaydırıcı.
#include "../app.h"
#include "../pclink.h"

namespace {
using namespace ui;

constexpr int MAX_APPS = 8;

struct Entry {
  int pid = 0;
  int vol = 0;
  bool muted = false;
  String name;
};

lv_obj_t* outLabel;
lv_obj_t* list;
lv_obj_t* emptyLabel;

Entry current[MAX_APPS];
int currentCount = 0;
Entry incoming[MAX_APPS];
int incomingCount = 0;

lv_obj_t* sliders[MAX_APPS];
lv_obj_t* valueLabels[MAX_APPS];
int draggingPid = 0;
uint32_t dragEndMs = 0;
uint32_t lastSendMs = 0;

void onOutClick(lv_event_t*) {
  lv_label_set_text(outLabel, LV_SYMBOL_REFRESH "  Değiştiriliyor...");
  pclink::send("OUT", "NEXT");
}

void sendVol(int pid, int vol) {
  pclink::send("MIXSET", String(pid) + "|" + String(vol));
}

void onSlider(lv_event_t* e) {
  lv_event_code_t code = lv_event_get_code(e);
  lv_obj_t* s = lv_event_get_target(e);
  int idx = (int)(intptr_t)lv_event_get_user_data(e);
  if (idx < 0 || idx >= currentCount) return;
  int pid = current[idx].pid;
  int v = lv_slider_get_value(s);

  if (code == LV_EVENT_PRESSED) {
    draggingPid = pid;
    setSwipeEnabled(false);
  } else if (code == LV_EVENT_VALUE_CHANGED) {
    current[idx].vol = v;
    lv_label_set_text_fmt(valueLabels[idx], "%d", v);
    if (millis() - lastSendMs > 60) {
      sendVol(pid, v);
      lastSendMs = millis();
    }
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    draggingPid = 0;
    dragEndMs = millis();
    setSwipeEnabled(true);
    sendVol(pid, v);
  }
}

void rebuild() {
  lv_obj_clean(list);
  for (int i = 0; i < currentCount; i++) {
    lv_obj_t* row = lv_obj_create(list);
    lv_obj_set_size(row, 166, 46);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* name = lv_label_create(row);
    lv_obj_set_width(name, 124);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_label_set_text(name, current[i].name.c_str());
    lv_obj_align(name, LV_ALIGN_TOP_LEFT, 2, 0);

    lv_obj_t* val = lv_label_create(row);
    lv_label_set_text_fmt(val, "%d", current[i].vol);
    lv_obj_set_style_text_color(val, lv_color_hex(COLOR_DIM), 0);
    lv_obj_align(val, LV_ALIGN_TOP_RIGHT, -2, 0);
    valueLabels[i] = val;

    lv_obj_t* s = lv_slider_create(row);
    lv_obj_set_size(s, 150, 8);
    lv_obj_align(s, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_slider_set_range(s, 0, 100);
    lv_slider_set_value(s, current[i].vol, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s, lv_color_hex(COLOR_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s, lv_color_hex(current[i].muted ? COLOR_MUTED : COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s, lv_color_white(), LV_PART_KNOB);
    lv_obj_set_style_pad_all(s, 4, LV_PART_KNOB);
    lv_obj_set_ext_click_area(s, 12);
    lv_obj_add_event_cb(s, onSlider, LV_EVENT_ALL, (void*)(intptr_t)i);
    sliders[i] = s;
  }
  if (currentCount == 0) lv_obj_clear_flag(emptyLabel, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(emptyLabel, LV_OBJ_FLAG_HIDDEN);
}

void applyIncoming() {
  bool same = (incomingCount == currentCount);
  for (int i = 0; same && i < incomingCount; i++)
    same = incoming[i].pid == current[i].pid && incoming[i].name == current[i].name;

  if (!same) {
    if (draggingPid) return;  // sürüklerken listeyi yeniden kurma
    for (int i = 0; i < incomingCount; i++) current[i] = incoming[i];
    currentCount = incomingCount;
    rebuild();
    return;
  }
  // Yapı aynı: sadece değerleri güncelle
  for (int i = 0; i < currentCount; i++) {
    if (current[i].pid == draggingPid || millis() - dragEndMs < 600) continue;
    current[i].vol = incoming[i].vol;
    current[i].muted = incoming[i].muted;
    lv_slider_set_value(sliders[i], current[i].vol, LV_ANIM_OFF);
    lv_label_set_text_fmt(valueLabels[i], "%d", current[i].vol);
    lv_obj_set_style_bg_color(sliders[i], lv_color_hex(current[i].muted ? COLOR_MUTED : COLOR_ACCENT),
                              LV_PART_INDICATOR);
  }
}

void create(lv_obj_t* page) {
  makeTitle(page, "Mikser");

  lv_obj_t* outBtn = lv_btn_create(page);
  lv_obj_set_size(outBtn, 176, 34);
  lv_obj_align(outBtn, LV_ALIGN_CENTER, 0, -66);
  lv_obj_set_style_radius(outBtn, 17, 0);
  lv_obj_set_style_shadow_width(outBtn, 0, 0);
  lv_obj_set_style_bg_color(outBtn, lv_color_hex(COLOR_TRACK), 0);
  lv_obj_set_style_bg_color(outBtn, lv_color_hex(COLOR_ACCENT), LV_STATE_PRESSED);
  lv_obj_add_event_cb(outBtn, onOutClick, LV_EVENT_CLICKED, nullptr);
  outLabel = lv_label_create(outBtn);
  lv_obj_set_width(outLabel, 156);
  lv_label_set_long_mode(outLabel, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(outLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(outLabel, LV_SYMBOL_VOLUME_MAX "  ...");
  lv_obj_center(outLabel);

  list = lv_obj_create(page);
  lv_obj_set_size(list, 176, 136);
  lv_obj_align(list, LV_ALIGN_CENTER, 0, 34);
  lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(list, 0, 0);
  lv_obj_set_style_pad_all(list, 2, 0);
  lv_obj_set_style_pad_row(list, 4, 0);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);

  emptyLabel = lv_label_create(page);
  lv_label_set_text(emptyLabel, "Ses çalan\nuygulama yok");
  lv_obj_set_style_text_align(emptyLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(emptyLabel, lv_color_hex(COLOR_MUTED), 0);
  lv_obj_align(emptyLabel, LV_ALIGN_CENTER, 0, 20);
}

void onMessage(const String& key, const String& value) {
  if (key == "MIX") {
    if (value == "BEGIN") incomingCount = 0;
    else if (value == "END") applyIncoming();
  } else if (key == "MIXI") {  // pid|vol|muted|ad
    if (incomingCount >= MAX_APPS) return;
    String p[4];
    if (split(value, '|', p, 4) < 4) return;
    Entry& e = incoming[incomingCount++];
    e.pid = p[0].toInt();
    e.vol = constrain(p[1].toInt(), 0, 100);
    e.muted = p[2] == "1";
    e.name = p[3];
  } else if (key == "OUT") {
    String t = String(LV_SYMBOL_VOLUME_MAX "  ") + value;
    lv_label_set_text(outLabel, t.c_str());
  }
}

}  // namespace

extern const App MIXER_APP = {"Mikser", create, onMessage, nullptr};
