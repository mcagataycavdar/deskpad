// Zar: gerçek zamanlı 3D render (dice3d). Üstteki yazı = zar tipi,
// masaya dokun veya cihazı salla = at. Başka sayfadayken sallarsan buraya gelir.
#include <utility>

#include "../app.h"
#include "../dice3d.h"
#include "../imu.h"

namespace pet {
bool handleShake();
}
namespace sandpage {
bool active();
}

namespace {
using namespace ui;
using namespace dice3d;

constexpr int CW = 240, CH = 150;          // canvas boyutu (ekran genişliği)
constexpr uint32_t ROLL_MS = 1700;
constexpr uint32_t SECOND_DIE_DELAY = 90;  // 2×D6'da ikinci zar biraz geç gelsin
constexpr int HISTORY_LEN = 5;

constexpr uint32_t FELT_HEX = 0x0E2E28;    // dice3d::FELT ile aynı renk
constexpr uint32_t GOLD = 0xFFCE5C;

enum Mode { ONE_D6 = 0, TWO_D6, ONE_D20, MODE_COUNT };
const char* MODE_NAMES[] = {"1 × D6", "2 × D6", "D20"};

struct DieAnim {
  Kind kind;
  int value;
  Mat3 rest;         // sonuçta duracağı dönüş
  Vec3 axis;         // takla ekseni
  float spin;        // toplam takla açısı (radyan)
  float restX, restY, size;
  float startX;
  float bounces;
  uint32_t delay;
};

lv_obj_t* page;
lv_obj_t* canvas;
lv_obj_t* modeLabel;
lv_obj_t* resultLabel;
lv_obj_t* subLabel;
lv_obj_t* glow;

Mode mode = ONE_D6;
DieAnim dice[2];
int diceCount = 1;
bool rolling = false;
bool hasRolled = false;
uint32_t rollStart = 0;
uint32_t lastIdleFrame = 0;
Mat3 idleBase;
int history[HISTORY_LEN];
int historyCount = 0;

float frand(float a, float b) { return a + (b - a) * (random(0, 10001) / 10000.0f); }

void layoutDice() {
  diceCount = (mode == TWO_D6) ? 2 : 1;
  for (int i = 0; i < diceCount; i++) {
    DieAnim& d = dice[i];
    d.kind = (mode == ONE_D20) ? D20 : D6;
    if (diceCount == 1) {
      d.restX = CW / 2;
      d.restY = 82;
      d.size = (d.kind == D20) ? 52 : 46;
    } else {
      d.restX = (i == 0) ? 76 : 164;
      d.restY = 86;
      d.size = 33;
    }
  }
}

// ---- render
void renderPoses(Pose* poses, int n) {
  clear();
  for (int i = 0; i < n; i++) drawShadow(poses[i]);
  // arkadaki (havada daha az olan) önce çizilsin
  if (n == 2 && poses[0].lift < poses[1].lift) std::swap(poses[0], poses[1]);
  for (int i = 0; i < n; i++) drawDie(dice[0].kind, poses[i]);
  lv_obj_invalidate(canvas);
}

void renderIdle(uint32_t now) {
  float t = now / 1000.0f;
  Pose poses[2];
  for (int i = 0; i < diceCount; i++) {
    Pose& p = poses[i];
    float ph = t + i * 1.7f;
    p.rot = mul(axisAngle({0.35f, 1.0f, 0.15f}, ph * 0.9f), idleBase);
    p.rot = mul(axisAngle({1.0f, 0.0f, 0.3f}, sinf(ph * 0.7f) * 0.5f), p.rot);
    p.cx = dice[i].restX;
    p.cy = dice[i].restY;
    p.size = dice[i].size;
    p.lift = 0.25f + 0.12f * sinf(ph * 2.1f);  // havada süzülme
  }
  renderPoses(poses, diceCount);
}

// p: 0..1 ilerleme
Pose poseAt(const DieAnim& d, float p) {
  Pose ps;
  float rem = 1.0f - p;
  // takla: hızla başlar, yavaşlayarak sonuç yüzüne oturur
  float ang = d.spin * powf(rem, 2.5f);
  ps.rot = mul(d.rest, axisAngle(d.axis, ang));
  // yandan gelip yerine kayar
  ps.cx = d.restX + (d.startX - d.restX) * powf(rem, 2.0f);
  ps.cy = d.restY;
  ps.size = d.size;
  // azalan sekmeler
  ps.lift = fabsf(sinf((float)M_PI * d.bounces * powf(p, 0.72f))) * powf(rem, 1.5f) * 1.1f;
  return ps;
}

// ---- sonuç efektleri
void opaExec(void* obj, int32_t v) { lv_obj_set_style_opa((lv_obj_t*)obj, (lv_opa_t)v, 0); }
void riseExec(void* obj, int32_t v) { lv_obj_set_style_translate_y((lv_obj_t*)obj, (lv_coord_t)v, 0); }
void glowSizeExec(void* obj, int32_t v) {
  lv_obj_set_size((lv_obj_t*)obj, v, v);
  lv_obj_align((lv_obj_t*)obj, LV_ALIGN_CENTER, 0, -8);
}

void popResult() {
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, resultLabel);
  lv_anim_set_exec_cb(&a, riseExec);
  lv_anim_set_values(&a, 18, 0);
  lv_anim_set_time(&a, 420);
  lv_anim_set_path_cb(&a, lv_anim_path_overshoot);
  lv_anim_start(&a);

  lv_anim_set_exec_cb(&a, opaExec);
  lv_anim_set_values(&a, 0, 255);
  lv_anim_set_time(&a, 250);
  lv_anim_set_path_cb(&a, lv_anim_path_linear);
  lv_anim_start(&a);
}

void flashGlow(uint32_t color) {
  lv_obj_set_style_border_color(glow, lv_color_hex(color), 0);
  lv_obj_clear_flag(glow, LV_OBJ_FLAG_HIDDEN);

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, glow);
  lv_anim_set_exec_cb(&a, glowSizeExec);
  lv_anim_set_values(&a, 70, 200);
  lv_anim_set_time(&a, 900);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_set_repeat_count(&a, 2);
  lv_anim_start(&a);

  lv_anim_set_exec_cb(&a, opaExec);
  lv_anim_set_values(&a, 255, 0);
  lv_anim_start(&a);
}

void addHistory(int total) {
  if (historyCount == HISTORY_LEN) {
    memmove(history, history + 1, sizeof(int) * (HISTORY_LEN - 1));
    historyCount--;
  }
  history[historyCount++] = total;
}

String historyText() {
  String s;
  for (int i = historyCount - 2; i >= 0; i--) {
    s += String(history[i]);
    if (i > 0) s += "  ·  ";
  }
  return s;
}

void settle() {
  rolling = false;
  hasRolled = true;
  Pose poses[2];
  int total = 0;
  for (int i = 0; i < diceCount; i++) {
    poses[i] = poseAt(dice[i], 1.0f);
    total += dice[i].value;
  }
  renderPoses(poses, diceCount);

  lv_label_set_text_fmt(resultLabel, "%d", total);
  uint32_t color = 0xFFFFFF;
  String sub;
  if (diceCount == 2) {
    sub = String(dice[0].value) + " + " + String(dice[1].value);
    if (dice[0].value == dice[1].value) sub += "  çift!";
  } else if (mode == ONE_D20 && total == 20) {
    color = GOLD;
    sub = "KRİTİK!";
    flashGlow(GOLD);
  } else if (mode == ONE_D20 && total == 1) {
    color = COLOR_ERROR;
    sub = "Kritik başarısızlık";
    flashGlow(COLOR_ERROR);
  }
  addHistory(total);
  if (sub.length() == 0) sub = historyText();
  lv_obj_set_style_text_color(resultLabel, lv_color_hex(color), 0);
  lv_label_set_text(subLabel, sub.c_str());
  popResult();
}

void roll() {
  if (rolling) return;
  rolling = true;
  rollStart = millis();
  lv_label_set_text(resultLabel, "");
  lv_label_set_text(subLabel, "");
  lv_obj_add_flag(glow, LV_OBJ_FLAG_HIDDEN);

  float side = random(0, 2) ? 1.0f : -1.0f;
  for (int i = 0; i < diceCount; i++) {
    DieAnim& d = dice[i];
    d.value = (d.kind == D20) ? (int)random(1, 21) : (int)random(1, 7);
    d.rest = restingRotation(d.kind, d.value, frand(-0.18f, 0.18f));
    d.axis = {frand(-1, 1), frand(-1, 1), frand(-0.4f, 0.4f)};
    if (fabsf(d.axis.x) + fabsf(d.axis.y) < 0.4f) d.axis.x = 1;
    d.spin = frand(11.0f, 16.0f);
    float dir = (diceCount == 2) ? (i == 0 ? -1.0f : 1.0f) : side;
    d.startX = d.restX + dir * frand(80, 110);
    d.bounces = frand(2.6f, 3.4f);
    d.delay = i * SECOND_DIE_DELAY;
  }
}

void frameTimer(lv_timer_t*) {
  uint32_t now = millis();
  if (rolling) {
    Pose poses[2];
    bool done = true;
    for (int i = 0; i < diceCount; i++) {
      int32_t el = (int32_t)(now - rollStart) - (int32_t)dice[i].delay;
      float p = el <= 0 ? 0 : fminf(1.0f, el / (float)ROLL_MS);
      if (p < 1) done = false;
      poses[i] = poseAt(dice[i], p);
    }
    if (done) settle();
    else renderPoses(poses, diceCount);
    return;
  }
  // Henüz atılmadıysa ve sayfa görünürse zar havada döner
  if (!hasRolled && isActivePage(page) && !overlayActive() && now - lastIdleFrame > 30) {
    lastIdleFrame = now;
    renderIdle(now);
  }
}

void resetMode() {
  layoutDice();
  hasRolled = false;
  historyCount = 0;
  lv_label_set_text(modeLabel, MODE_NAMES[mode]);
  lv_label_set_text(resultLabel, "");
  lv_label_set_text(subLabel, "Dokun veya salla");
  lv_obj_add_flag(glow, LV_OBJ_FLAG_HIDDEN);
  renderIdle(millis());
}

void onCanvasClick(lv_event_t*) { roll(); }

void onModeClick(lv_event_t*) {
  if (rolling) return;
  mode = (Mode)((mode + 1) % MODE_COUNT);
  resetMode();
}

void create(lv_obj_t* p) {
  page = p;

  // Çuha masa
  lv_obj_t* table = lv_obj_create(page);
  lv_obj_set_size(table, 240, 240);
  lv_obj_center(table);
  lv_obj_set_style_radius(table, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(table, lv_color_hex(FELT_HEX), 0);
  lv_obj_set_style_border_color(table, lv_color_hex(0x8A6D3B), 0);
  lv_obj_set_style_border_width(table, 3, 0);
  lv_obj_set_style_border_opa(table, LV_OPA_70, 0);
  lv_obj_set_style_pad_all(table, 0, 0);
  lv_obj_clear_flag(table, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(table, LV_OBJ_FLAG_CLICKABLE);

  // Kritik efekt halkası
  glow = lv_obj_create(page);
  lv_obj_set_size(glow, 120, 120);
  lv_obj_align(glow, LV_ALIGN_CENTER, 0, -8);
  lv_obj_set_style_radius(glow, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(glow, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(glow, 5, 0);
  lv_obj_clear_flag(glow, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(glow, LV_OBJ_FLAG_HIDDEN);

  // 3D sahne
  canvas = lv_canvas_create(page);
  if (dice3d::begin(CW, CH)) {
    lv_canvas_set_buffer(canvas, dice3d::buffer(), CW, CH, LV_IMG_CF_TRUE_COLOR);
  }
  lv_obj_align(canvas, LV_ALIGN_CENTER, 0, -14);
  lv_obj_add_flag(canvas, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(canvas, onCanvasClick, LV_EVENT_CLICKED, nullptr);
  lv_obj_move_foreground(glow);

  // Zar tipi seçici
  lv_obj_t* modeBtn = lv_btn_create(page);
  lv_obj_set_size(modeBtn, 84, 24);
  lv_obj_align(modeBtn, LV_ALIGN_CENTER, 0, -100);
  lv_obj_set_style_radius(modeBtn, 12, 0);
  lv_obj_set_style_shadow_width(modeBtn, 0, 0);
  lv_obj_set_style_pad_all(modeBtn, 0, 0);
  lv_obj_set_style_bg_color(modeBtn, lv_color_hex(0x061814), 0);
  lv_obj_set_style_bg_opa(modeBtn, LV_OPA_80, 0);
  lv_obj_set_style_bg_color(modeBtn, lv_color_hex(COLOR_ACCENT), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(modeBtn, lv_color_hex(0x8A6D3B), 0);
  lv_obj_set_style_border_width(modeBtn, 1, 0);
  lv_obj_add_event_cb(modeBtn, onModeClick, LV_EVENT_CLICKED, nullptr);
  modeLabel = lv_label_create(modeBtn);
  lv_obj_set_style_text_color(modeLabel, lv_color_hex(0xE9D8A6), 0);
  lv_obj_center(modeLabel);

  resultLabel = lv_label_create(page);
  lv_obj_set_style_text_font(resultLabel, &lv_font_montserrat_40, 0);
  lv_obj_align(resultLabel, LV_ALIGN_CENTER, 0, 78);

  subLabel = lv_label_create(page);
  lv_obj_set_width(subLabel, 130);
  lv_label_set_long_mode(subLabel, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(subLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(subLabel, lv_color_hex(0xB8C4BE), 0);
  lv_obj_align(subLabel, LV_ALIGN_CENTER, 0, 104);

  idleBase = mul(axisAngle({1, 0, 0}, 0.6f), axisAngle({0, 1, 0}, 0.5f));
  resetMode();
  lv_timer_create(frameTimer, 16, nullptr);
}

void appLoop() {
  if (imu::takeShake()) {
    if (pet::handleShake()) return;  // Pıtır görünürken başı döner
    if (sandpage::active()) return;  // kum sayfasında sallamak kumu sallar
    if (!isActivePage(page)) showPage(page);
    roll();
  }
}

}  // namespace

extern const App DICE_APP = {"Zar", create, nullptr, appLoop};
