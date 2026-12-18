// Kum âlemi: kum saati (1/3/5 dk), serbest kum, su.
// Simülasyon ikinci çekirdekte (core 0) 60 Hz koşar; çizim LVGL tarafında.
// Ekrana dokun = sıradaki mod. Cihazı ters çevir = kum saati tersine akar.
#include <esp_heap_caps.h>

#include "../app.h"
#include "../imu.h"
#include "../sand_sim.h"

namespace {
using namespace ui;

constexpr int S = 240;  // canvas = tüm ekran
constexpr int CELL = S / sand::G;

struct ModeDef {
  sand::Mode mode;
  uint32_t seconds;
  const char* name;
};
const ModeDef MODES[] = {
    {sand::HOURGLASS, 60, "Kum saati · 1 dk"},
    {sand::HOURGLASS, 180, "Kum saati · 3 dk"},
    {sand::HOURGLASS, 300, "Kum saati · 5 dk"},
    {sand::FREE_SAND, 0, "Kum"},
    {sand::WATER_MODE, 0, "Su"},
};
constexpr int MODE_COUNT = sizeof(MODES) / sizeof(MODES[0]);

lv_obj_t* page;
lv_obj_t* canvas;
lv_obj_t* timeLabel;
lv_obj_t* modeToast;
lv_color_t* fb = nullptr;
lv_color_t palette[256];

volatile int modeIdx = 0;
volatile int requestedMode = 0;  // sim görevi uygular (veri yarışı olmasın)
volatile bool simReady = false;

// ---- simülasyon görevi (core 0)
void simTask(void*) {
  int applied = -1;
  uint32_t last = millis();
  for (;;) {
    if (requestedMode != applied) {
      applied = requestedMode;
      simReady = false;
      sand::setup(MODES[applied].mode, MODES[applied].seconds);
      simReady = true;
    }
    uint32_t now = millis();
    float dt = (now - last) / 1000.0f;
    last = now;
    float gx, gy;
    imu::screenGravity(gx, gy);
    sand::step(gx, gy, dt > 0.1f ? 0.1f : dt);
    vTaskDelay(pdMS_TO_TICKS(16));
  }
}

// ---- çizim
void buildPalette() {
  for (int i = 0; i < 256; i++) palette[i] = lv_color_black();
  palette[sand::EMPTY] = lv_color_hex(0x10151F);  // camın içi: hafif mavi gölge
  palette[sand::WALL] = lv_color_black();
  palette[sand::GLASS] = lv_color_hex(0x8FA3B8);
  const uint32_t sandC[4] = {0xE6BE78, 0xDAAC62, 0xF0CD8C, 0xCDA05A};
  const uint32_t waterC[4] = {0x2878DC, 0x1E64C8, 0x3C8CEB, 0x236ED2};
  for (int i = 0; i < 4; i++) {
    palette[sand::SAND | i] = lv_color_hex(sandC[i]);
    palette[sand::WATER | i] = lv_color_hex(waterC[i]);
  }
}

void render() {
  if (!fb || !simReady) return;
  const uint8_t* g = sand::grid;
  for (int cy = 0; cy < sand::G; cy++) {
    lv_color_t* row0 = fb + (cy * CELL) * S;
    lv_color_t* row1 = row0 + S;
    for (int cx = 0; cx < sand::G; cx++) {
      lv_color_t c = palette[g[cy * sand::G + cx]];
      int x = cx * CELL;
      row0[x] = row0[x + 1] = row1[x] = row1[x + 1] = c;
    }
  }
  lv_obj_invalidate(canvas);
}

void frameTimer(lv_timer_t*) {
  if (!isActivePage(page) || overlayActive()) return;
  render();

  static uint32_t lastLabel = 0;
  if (millis() - lastLabel < 250) return;
  lastLabel = millis();
  const ModeDef& m = MODES[modeIdx];
  if (m.mode != sand::HOURGLASS) {
    lv_label_set_text(timeLabel, "");
    return;
  }
  if (sand::hourglassDone()) {
    lv_label_set_text(timeLabel, "Bitti!");
    // cam nabız gibi parlasın
    bool on = (millis() / 400) & 1;
    palette[sand::GLASS] = lv_color_hex(on ? COLOR_ACCENT : 0x8FA3B8);
    return;
  }
  palette[sand::GLASS] = lv_color_hex(0x8FA3B8);
  int sec = (int)(sand::remainingSeconds() + 0.5f);
  lv_label_set_text_fmt(timeLabel, "%d:%02d", sec / 60, sec % 60);
}

void showModeToast() {
  lv_label_set_text(modeToast, MODES[modeIdx].name);
  lv_obj_clear_flag(modeToast, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_opa(modeToast, LV_OPA_COVER, 0);
  lv_obj_fade_out(modeToast, 300, 1200);
}

void onTap(lv_event_t*) {
  modeIdx = (modeIdx + 1) % MODE_COUNT;
  requestedMode = modeIdx;
  showModeToast();
}

void create(lv_obj_t* p) {
  page = p;
  buildPalette();

  size_t bytes = S * S * sizeof(lv_color_t);
  fb = (lv_color_t*)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!fb) fb = (lv_color_t*)heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

  canvas = lv_canvas_create(page);
  if (fb) {
    for (int i = 0; i < S * S; i++) fb[i] = lv_color_black();
    lv_canvas_set_buffer(canvas, fb, S, S, LV_IMG_CF_TRUE_COLOR);
  }
  lv_obj_center(canvas);
  lv_obj_add_flag(canvas, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(canvas, onTap, LV_EVENT_CLICKED, nullptr);

  timeLabel = lv_label_create(page);
  lv_obj_set_style_text_font(timeLabel, &tr_20, 0);
  lv_obj_set_style_text_color(timeLabel, lv_color_hex(0xE9D8A6), 0);
  lv_label_set_text(timeLabel, "");
  lv_obj_align(timeLabel, LV_ALIGN_CENTER, 62, 0);

  modeToast = lv_label_create(page);
  lv_obj_set_style_text_font(modeToast, &tr_16, 0);
  lv_obj_set_style_bg_color(modeToast, lv_color_hex(0x111827), 0);
  lv_obj_set_style_bg_opa(modeToast, LV_OPA_80, 0);
  lv_obj_set_style_radius(modeToast, 12, 0);
  lv_obj_set_style_pad_hor(modeToast, 12, 0);
  lv_obj_set_style_pad_ver(modeToast, 5, 0);
  lv_obj_align(modeToast, LV_ALIGN_CENTER, 0, 0);
  lv_obj_add_flag(modeToast, LV_OBJ_FLAG_HIDDEN);

  xTaskCreatePinnedToCore(simTask, "sand", 4096, nullptr, 1, nullptr, 0);
  lv_timer_create(frameTimer, 16, nullptr);
}

}  // namespace

namespace sandpage {
bool active() { return isActivePage(page); }
}

extern const App SAND_APP = {"Kum", create, nullptr, nullptr};
