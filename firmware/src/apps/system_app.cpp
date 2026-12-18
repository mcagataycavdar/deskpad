// Sistem: CPU, RAM, GPU kullanımı (+ GPU sıcaklığı) yuvarlak göstergelerle.
#include "../app.h"
#include "../pclink.h"

namespace {
using namespace ui;

struct Gauge {
  lv_obj_t* arc;
  lv_obj_t* value;
  lv_obj_t* sub;
};

Gauge cpu, ram, gpu;

Gauge makeGauge(lv_obj_t* page, const char* name, int size, int x, int y) {
  Gauge g;
  g.arc = lv_arc_create(page);
  lv_obj_set_size(g.arc, size, size);
  lv_obj_align(g.arc, LV_ALIGN_CENTER, x, y);
  lv_arc_set_rotation(g.arc, 135);
  lv_arc_set_bg_angles(g.arc, 0, 270);
  lv_arc_set_range(g.arc, 0, 100);
  lv_arc_set_value(g.arc, 0);
  lv_obj_remove_style(g.arc, nullptr, LV_PART_KNOB);
  lv_obj_clear_flag(g.arc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(g.arc, 8, LV_PART_MAIN);
  lv_obj_set_style_arc_width(g.arc, 8, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(g.arc, lv_color_hex(COLOR_TRACK), LV_PART_MAIN);
  lv_obj_set_style_arc_color(g.arc, lv_color_hex(COLOR_ACCENT), LV_PART_INDICATOR);

  g.value = lv_label_create(g.arc);
  lv_obj_set_style_text_font(g.value, &tr_20, 0);
  lv_label_set_text(g.value, "--");
  lv_obj_align(g.value, LV_ALIGN_CENTER, 0, -6);

  g.sub = lv_label_create(g.arc);
  lv_obj_set_style_text_color(g.sub, lv_color_hex(COLOR_DIM), 0);
  lv_label_set_text(g.sub, name);
  lv_obj_align(g.sub, LV_ALIGN_CENTER, 0, 14);
  return g;
}

void setGauge(Gauge& g, int pct) {
  if (pct < 0) {
    lv_arc_set_value(g.arc, 0);
    lv_label_set_text(g.value, "--");
    return;
  }
  pct = constrain(pct, 0, 100);
  lv_arc_set_value(g.arc, pct);
  lv_label_set_text_fmt(g.value, "%d%%", pct);
  uint32_t c = pct >= 90 ? COLOR_ERROR : (pct >= 70 ? COLOR_WARN : COLOR_ACCENT);
  lv_obj_set_style_arc_color(g.arc, lv_color_hex(c), LV_PART_INDICATOR);
}

void create(lv_obj_t* page) {
  makeTitle(page, "Sistem");
  cpu = makeGauge(page, "CPU", 92, -50, -22);
  ram = makeGauge(page, "RAM", 92, 50, -22);
  gpu = makeGauge(page, "GPU", 92, 0, 62);
}

void onMessage(const String& key, const String& value) {
  if (key != "SYS") return;
  String p[4];  // cpu|ram|gpu|gpuSıcaklık  (-1 = yok)
  if (split(value, '|', p, 4) < 4) return;
  setGauge(cpu, p[0].toInt());
  setGauge(ram, p[1].toInt());
  setGauge(gpu, p[2].toInt());
  int t = p[3].toInt();
  if (t >= 0) lv_label_set_text_fmt(gpu.sub, "GPU %d°C", t);
  else lv_label_set_text(gpu.sub, "GPU");
}

}  // namespace

extern const App SYSTEM_APP = {"Sistem", create, onMessage, nullptr};
