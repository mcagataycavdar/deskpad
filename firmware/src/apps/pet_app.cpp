// Pıtır: masada yaşayan jöle yaratık.
// - Tokluk / Mutluluk / Enerji kartın flash belleğinde (NVS) saklanır, elektrik gitse de kalır.
// - PC'den gelen saat ile kart kapalıyken geçen süre de hesaba katılır.
// - Dokun = okşa, Ye / Oyna / Uyu butonları, salla = başı döner,
//   müzik çalınca dans eder, sen bilgisayardan uzaklaşınca uyur.
#include <Preferences.h>

#include "../app.h"
#include "../clock.h"
#include "../imu.h"

namespace {
using namespace ui;

constexpr const char* NAME = "Pıtır";

constexpr uint32_t COL_HUNGER = 0xF4A261;
constexpr uint32_t COL_HAPPY = 0xFF6FA8;
constexpr uint32_t COL_ENERGY = 0xFFD166;
constexpr uint32_t COL_PUPIL = 0x14202B;

// ---- durum
struct Stats {
  float tok = 80, mutlu = 80, enerji = 80;
  bool asleep = false;
  uint32_t born = 0;  // unix, saat bilinince atanır
  uint32_t last = 0;  // son kayıt anı (unix)
} st;

Preferences prefs;
bool dirty = false;
uint32_t dirtySince = 0, lastSaveMs = 0;
bool timeApplied = false;
bool musicPlaying = false;
uint32_t pcIdleSec = 0;
bool autoSlept = false;

enum Action { NONE, EAT, PLAY, PET, DIZZY };
Action action = NONE;
uint32_t actionStart = 0;
uint32_t lastPetMs = 0;

// ---- görsel nesneler
lv_obj_t* page;
lv_obj_t* body;
lv_obj_t* shadow;
lv_obj_t* eye[2];
lv_obj_t* pupil[2];
lv_obj_t* shine[2];
lv_obj_t* cheek[2];
lv_obj_t* mouthArc;
lv_obj_t* mouthO;
lv_obj_t* mouthLine;
lv_obj_t* bubble;
lv_obj_t* nameLabel;
lv_obj_t* statArc[3];
lv_obj_t* sleepBtnLabel;
lv_obj_t* food;
lv_obj_t* hearts[3];
lv_obj_t* zzz[3];

uint32_t nextBlink = 0, blinkStart = 0;
float lookX = 0, lookY = 0, glanceX = 0, glanceY = 0;
uint32_t nextGlance = 0, bubbleUntil = 0, nextChatter = 0;

float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

// ---- kalıcılık
void load() {
  prefs.begin("pet", false);
  st.tok = prefs.getFloat("tok", 80);
  st.mutlu = prefs.getFloat("mut", 80);
  st.enerji = prefs.getFloat("enr", 80);
  st.asleep = prefs.getBool("slp", false);
  st.born = prefs.getUInt("born", 0);
  st.last = prefs.getUInt("last", 0);
}

void save() {
  if (clock_::known()) st.last = clock_::now();
  prefs.putFloat("tok", st.tok);
  prefs.putFloat("mut", st.mutlu);
  prefs.putFloat("enr", st.enerji);
  prefs.putBool("slp", st.asleep);
  prefs.putUInt("born", st.born);
  prefs.putUInt("last", st.last);
  dirty = false;
  lastSaveMs = millis();
}

void markDirty() {
  if (!dirty) dirtySince = millis();
  dirty = true;
}

// hours: geçen süre (saat), offline: kart kapalıyken (daha yavaş)
void decay(float hours, bool offline) {
  float k = offline ? 0.5f : 1.0f;
  bool sick = st.tok < 15;
  if (st.asleep || offline) {
    st.tok -= 3 * hours * k;
    st.mutlu -= 1 * hours * k;
    st.enerji += 20 * hours;
  } else {
    st.tok -= 6 * hours;
    st.mutlu -= (sick ? 8 : 4) * hours;
    st.enerji -= 5 * hours;
    if (musicPlaying) st.mutlu += 6 * hours;
  }
  st.tok = clampf(st.tok, 0, 100);
  st.mutlu = clampf(st.mutlu, 0, 100);
  st.enerji = clampf(st.enerji, 0, 100);
}

int ageDays() {
  if (!st.born || !clock_::known()) return 1;
  return (int)((clock_::now() - st.born) / 86400) + 1;
}

// ---- konuşma balonu
void say(const char* text, uint32_t ms = 2800) {
  lv_label_set_text(bubble, text);
  lv_obj_clear_flag(bubble, LV_OBJ_FLAG_HIDDEN);
  bubbleUntil = millis() + ms;
}

// ---- ağız
enum Mouth { SMILE, BIG_SMILE, FLAT, FROWN, OPEN };
void setMouth(Mouth m) {
  lv_obj_add_flag(mouthArc, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(mouthO, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(mouthLine, LV_OBJ_FLAG_HIDDEN);
  switch (m) {
    case SMILE:
      lv_arc_set_bg_angles(mouthArc, 30, 150);
      lv_obj_align(mouthArc, LV_ALIGN_CENTER, 0, 6);
      lv_obj_clear_flag(mouthArc, LV_OBJ_FLAG_HIDDEN);
      break;
    case BIG_SMILE:
      lv_arc_set_bg_angles(mouthArc, 10, 170);
      lv_obj_align(mouthArc, LV_ALIGN_CENTER, 0, 6);
      lv_obj_clear_flag(mouthArc, LV_OBJ_FLAG_HIDDEN);
      break;
    case FROWN:
      lv_arc_set_bg_angles(mouthArc, 215, 325);
      lv_obj_align(mouthArc, LV_ALIGN_CENTER, 0, 24);
      lv_obj_clear_flag(mouthArc, LV_OBJ_FLAG_HIDDEN);
      break;
    case FLAT:
      lv_obj_clear_flag(mouthLine, LV_OBJ_FLAG_HIDDEN);
      break;
    case OPEN:
      lv_obj_clear_flag(mouthO, LV_OBJ_FLAG_HIDDEN);
      break;
  }
}

// ---- eylemler
void startAction(Action a) {
  action = a;
  actionStart = millis();
}

void onFeed(lv_event_t*) {
  if (st.asleep) return say("Zzz...");
  if (st.tok > 95) return say("Tokum!");
  st.tok = clampf(st.tok + 22, 0, 100);
  st.mutlu = clampf(st.mutlu + 2, 0, 100);
  startAction(EAT);
  say("Nyam nyam!", 1600);
  markDirty();
}

void onPlay(lv_event_t*) {
  if (st.asleep) return say("Zzz...");
  if (st.enerji < 15) return say("Çok yorgunum...");
  st.mutlu = clampf(st.mutlu + 18, 0, 100);
  st.enerji = clampf(st.enerji - 10, 0, 100);
  st.tok = clampf(st.tok - 4, 0, 100);
  startAction(PLAY);
  say("Yaşasın!", 1600);
  markDirty();
}

void setAsleep(bool s) {
  st.asleep = s;
  lv_label_set_text(sleepBtnLabel, s ? "Uyan" : "Uyu");
  if (!s) autoSlept = false;
  markDirty();
}

void onSleep(lv_event_t*) {
  setAsleep(!st.asleep);
  say(st.asleep ? "İyi geceler..." : "Günaydın!");
}

void onPetTap(lv_event_t*) {
  if (st.asleep) return;
  if (millis() - lastPetMs > 3000) {
    st.mutlu = clampf(st.mutlu + 4, 0, 100);
    markDirty();
  }
  lastPetMs = millis();
  startAction(PET);
}

// ---- çizim yardımcıları
lv_obj_t* circle(lv_obj_t* parent, int w, int h, uint32_t color) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

lv_obj_t* actionButton(const char* text, int x, int y, lv_event_cb_t cb) {
  lv_obj_t* b = lv_btn_create(page);
  lv_obj_set_size(b, 50, 30);
  lv_obj_align(b, LV_ALIGN_CENTER, x, y);
  lv_obj_set_style_radius(b, 15, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(COLOR_TRACK), 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(COLOR_ACCENT), LV_STATE_PRESSED);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* l = lv_label_create(b);
  lv_label_set_text(l, text);
  lv_obj_center(l);
  return l;
}

uint32_t bodyColor() {
  int d = ageDays();
  if (st.tok < 15) return 0x9BB85A;  // hasta: yeşilimsi
  if (d <= 1) return 0x7FE0C4;       // bebek
  if (d <= 6) return 0x2EC4B6;       // genç
  return 0x3A9BDC;                   // yetişkin
}

float bodyScale() {
  int d = ageDays();
  return d <= 1 ? 0.84f : (d <= 6 ? 0.93f : 1.0f);
}

void refreshStatic() {
  lv_arc_set_value(statArc[0], (int)st.tok);
  lv_arc_set_value(statArc[1], (int)st.mutlu);
  lv_arc_set_value(statArc[2], (int)st.enerji);
  const char* stage = ageDays() <= 1 ? "bebek" : (ageDays() <= 6 ? "genç" : "yetişkin");
  lv_label_set_text_fmt(nameLabel, "%s · %d. gün · %s", NAME, ageDays(), stage);

  uint32_t c = bodyColor();
  lv_color_t base = lv_color_hex(c);
  if (st.asleep) base = lv_color_darken(base, LV_OPA_40);
  lv_obj_set_style_bg_color(body, base, 0);
  lv_obj_set_style_bg_grad_color(body, lv_color_darken(base, LV_OPA_30), 0);
}

// ---- her kare
void animate() {
  uint32_t now = millis();
  float t = now / 1000.0f;
  float sc = bodyScale();
  float w = 112 * sc, h = 100 * sc;
  float ox = 0, oy = 0, sqx = 0, sqy = 0;
  float eyeOpen = 1.0f;
  float pupilR = 1.0f;

  // nefes
  float breath = sinf(t * (st.asleep ? 1.6f : 2.6f)) * (st.asleep ? 0.05f : 0.03f);
  sqy += breath;
  sqx -= breath * 0.5f;

  // dans (müzik)
  if (musicPlaying && !st.asleep && action == NONE) {
    ox += sinf(t * 7.5f) * 9;
    oy -= fabsf(sinf(t * 7.5f)) * 7;
    sqy -= fabsf(cosf(t * 7.5f)) * 0.06f;
  }

  float p = (now - actionStart) / 1000.0f;
  switch (action) {
    case PLAY: {  // iki zıplama, inişte basılma
      if (p > 1.6f) {
        action = NONE;
        break;
      }
      float ph = fmodf(p, 0.8f) / 0.8f;
      oy -= sinf(ph * (float)M_PI) * 34;
      float land = ph < 0.12f ? (0.12f - ph) / 0.12f : (ph > 0.9f ? (ph - 0.9f) / 0.1f : 0);
      sqy -= land * 0.22f;
      sqx += land * 0.22f;
      sqy += (ph > 0.15f && ph < 0.85f) ? 0.08f : 0;
      break;
    }
    case EAT:
      if (p > 1.6f) {
        action = NONE;
        lv_obj_add_flag(food, LV_OBJ_FLAG_HIDDEN);
        break;
      }
      if (p < 0.5f) {  // yemek ağıza uçar
        float k = p / 0.5f;
        lv_obj_clear_flag(food, LV_OBJ_FLAG_HIDDEN);
        lv_obj_align(food, LV_ALIGN_CENTER, (int)(70 * (1 - k)), (int)(-40 * (1 - k) + 10 + sinf(k * 3.14f) * -30));
      } else {
        lv_obj_add_flag(food, LV_OBJ_FLAG_HIDDEN);
      }
      break;
    case PET:
      if (p > 1.5f) {
        action = NONE;
        break;
      }
      eyeOpen = 0.15f;  // mutlu kısık gözler
      sqx += sinf(p * 12) * 0.04f;
      break;
    case DIZZY:
      if (p > 1.8f) action = NONE;
      break;
    default:
      break;
  }

  // göz kırpma
  if (now > nextBlink && !st.asleep) {
    blinkStart = now;
    nextBlink = now + 1800 + random(0, 4000);
  }
  if (now - blinkStart < 140) eyeOpen = fminf(eyeOpen, 0.1f);
  if (st.asleep) eyeOpen = 0.08f;

  // gövde
  int bw = (int)(w * (1 + sqx)), bh = (int)(h * (1 + sqy));
  lv_obj_set_size(body, bw, bh);
  lv_obj_align(body, LV_ALIGN_CENTER, (int)ox, (int)(oy + 8 + (h - bh) / 2));
  int shw = (int)(86 * sc * (1 - fminf(0.4f, -oy / 80.0f)));
  lv_obj_set_size(shadow, shw, 12);
  lv_obj_align(shadow, LV_ALIGN_CENTER, (int)ox, (int)(8 + h / 2 + 6));

  // gözler
  float gx, gy;
  imu::screenGravity(gx, gy);
  if (now > nextGlance) {
    glanceX = random(-4, 5);
    glanceY = random(-3, 4);
    nextGlance = now + 1500 + random(0, 3000);
  }
  float tx = clampf(gx * 7 + glanceX, -6, 6), ty = clampf(gy * 7 + glanceY, -6, 6);
  lookX += (tx - lookX) * 0.25f;
  lookY += (ty - lookY) * 0.25f;
  float px = lookX, py = lookY;
  if (action == DIZZY) {
    px = cosf(t * 14) * 6;
    py = sinf(t * 14) * 6;
  }
  int eh = (int)(30 * sc * eyeOpen);
  if (eh < 3) eh = 3;
  for (int i = 0; i < 2; i++) {
    lv_obj_set_size(eye[i], (int)(24 * sc), eh);
    lv_obj_align(eye[i], LV_ALIGN_CENTER, (int)((i ? 22 : -22) * sc), (int)(-12 * sc));
    bool showPupil = eyeOpen > 0.3f;
    if (showPupil) {
      lv_obj_clear_flag(pupil[i], LV_OBJ_FLAG_HIDDEN);
      lv_obj_clear_flag(shine[i], LV_OBJ_FLAG_HIDDEN);
      lv_obj_set_size(pupil[i], (int)(12 * sc * pupilR), (int)(14 * sc * pupilR));
      lv_obj_align(pupil[i], LV_ALIGN_CENTER, (int)px, (int)py);
      lv_obj_align(shine[i], LV_ALIGN_CENTER, (int)px - 2, (int)py - 3);
    } else {
      lv_obj_add_flag(pupil[i], LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(shine[i], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_align(cheek[i], LV_ALIGN_CENTER, (int)((i ? 36 : -36) * sc), (int)(8 * sc));
  }

  // ağız
  float mood = (st.tok + st.mutlu + st.enerji) / 3;
  if (action == EAT) setMouth(((now / 160) & 1) ? OPEN : FLAT);
  else if (action == PLAY || action == PET) setMouth(BIG_SMILE);
  else if (action == DIZZY) setMouth(OPEN);
  else if (st.asleep) setMouth(FLAT);
  else if (mood > 60) setMouth(SMILE);
  else if (mood > 30) setMouth(FLAT);
  else setMouth(FROWN);

  // kalpler (okşama)
  for (int i = 0; i < 3; i++) {
    if (action == PET) {
      float hp = fmodf(p * 1.3f + i * 0.33f, 1.0f);
      lv_obj_clear_flag(hearts[i], LV_OBJ_FLAG_HIDDEN);
      lv_obj_align(hearts[i], LV_ALIGN_CENTER, (i - 1) * 26 + (int)(sinf(hp * 6) * 5), (int)(-40 - hp * 40));
      lv_obj_set_style_opa(hearts[i], (lv_opa_t)(255 * (1 - hp)), 0);
    } else {
      lv_obj_add_flag(hearts[i], LV_OBJ_FLAG_HIDDEN);
    }
  }

  // Zzz
  for (int i = 0; i < 3; i++) {
    if (st.asleep) {
      float zp = fmodf(t * 0.35f + i * 0.33f, 1.0f);
      lv_obj_clear_flag(zzz[i], LV_OBJ_FLAG_HIDDEN);
      lv_obj_align(zzz[i], LV_ALIGN_CENTER, 40 + (int)(zp * 30), (int)(-30 - zp * 45));
      lv_obj_set_style_opa(zzz[i], (lv_opa_t)(255 * (1 - zp)), 0);
    } else {
      lv_obj_add_flag(zzz[i], LV_OBJ_FLAG_HIDDEN);
    }
  }

  if (bubbleUntil && now > bubbleUntil) {
    bubbleUntil = 0;
    lv_obj_add_flag(bubble, LV_OBJ_FLAG_HIDDEN);
  }
}

void frameTimer(lv_timer_t*) {
  if (isActivePage(page) && !overlayActive()) animate();
}

// ---- kendiliğinden konuşma
void chatter() {
  uint32_t now = millis();
  if (now < nextChatter || st.asleep) return;
  nextChatter = now + 25000 + random(0, 20000);
  int h = clock_::localHour();
  if (st.tok < 15) say("Hastayım... beni besler misin?");
  else if (st.tok < 35) say("Acıktım!");
  else if (st.enerji < 25 || (h >= 0 && h < 6)) say("Uykum geldi...");
  else if (st.mutlu < 35) say("Sıkıldım, oynayalım mı?");
  else if (musicPlaying) say("Bu şarkı güzelmiş!");
  else {
    const char* lines[] = {"Bugün harika!", "Seni gördüğüme sevindim", "Hey!", "Masada takılıyorum",
                           "Biraz salla beni :)"};
    say(lines[random(0, 5)]);
  }
}

void create(lv_obj_t* p) {
  page = p;
  load();

  // durum halkaları (üst kenar)
  const uint32_t cols[3] = {COL_HUNGER, COL_HAPPY, COL_ENERGY};
  const int seg[3][2] = {{207, 245}, {251, 289}, {295, 333}};
  for (int i = 0; i < 3; i++) {
    lv_obj_t* a = lv_arc_create(page);
    lv_obj_set_size(a, 232, 232);
    lv_arc_set_rotation(a, 0);  // açılar mutlak olsun (0 = sağ, 270 = üst)
    lv_obj_center(a);
    lv_arc_set_bg_angles(a, seg[i][0], seg[i][1]);
    lv_arc_set_range(a, 0, 100);
    lv_obj_remove_style(a, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(a, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, 6, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(COLOR_TRACK), LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, lv_color_hex(cols[i]), LV_PART_INDICATOR);
    statArc[i] = a;
  }

  nameLabel = lv_label_create(page);
  lv_obj_set_style_text_color(nameLabel, lv_color_hex(COLOR_DIM), 0);
  lv_obj_align(nameLabel, LV_ALIGN_CENTER, 0, -84);

  shadow = circle(page, 86, 12, 0x000000);
  lv_obj_set_style_bg_color(shadow, lv_color_hex(0x0B1A1F), 0);

  body = circle(page, 112, 100, 0x2EC4B6);
  lv_obj_set_style_radius(body, 48, 0);
  lv_obj_set_style_bg_grad_dir(body, LV_GRAD_DIR_VER, 0);
  lv_obj_add_flag(body, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(body, onPetTap, LV_EVENT_CLICKED, nullptr);

  // vücut parlaması
  lv_obj_t* gloss = circle(body, 30, 14, 0xFFFFFF);
  lv_obj_set_style_bg_opa(gloss, LV_OPA_30, 0);
  lv_obj_align(gloss, LV_ALIGN_TOP_LEFT, 18, 10);

  for (int i = 0; i < 2; i++) {
    cheek[i] = circle(body, 16, 9, 0xFF6FA8);
    lv_obj_set_style_bg_opa(cheek[i], LV_OPA_50, 0);
    eye[i] = circle(body, 24, 30, 0xFFFFFF);
    pupil[i] = circle(eye[i], 12, 14, COL_PUPIL);
    shine[i] = circle(eye[i], 4, 4, 0xFFFFFF);
  }

  mouthArc = lv_arc_create(body);
  lv_obj_set_size(mouthArc, 26, 26);
  lv_arc_set_rotation(mouthArc, 0);
  lv_obj_remove_style(mouthArc, nullptr, LV_PART_KNOB);
  lv_obj_set_style_arc_opa(mouthArc, LV_OPA_TRANSP, LV_PART_INDICATOR);
  lv_obj_set_style_arc_width(mouthArc, 4, LV_PART_MAIN);
  lv_obj_set_style_arc_color(mouthArc, lv_color_hex(COL_PUPIL), LV_PART_MAIN);
  lv_obj_set_style_pad_all(mouthArc, 0, 0);
  lv_obj_clear_flag(mouthArc, LV_OBJ_FLAG_CLICKABLE);

  mouthO = circle(body, 13, 13, COL_PUPIL);
  lv_obj_align(mouthO, LV_ALIGN_CENTER, 0, 16);
  mouthLine = circle(body, 14, 4, COL_PUPIL);
  lv_obj_align(mouthLine, LV_ALIGN_CENTER, 0, 16);

  food = circle(page, 14, 14, 0xF77F00);
  lv_obj_add_flag(food, LV_OBJ_FLAG_HIDDEN);

  for (int i = 0; i < 3; i++) {
    hearts[i] = circle(page, 10, 10, 0xFF4D8D);
    lv_obj_add_flag(hearts[i], LV_OBJ_FLAG_HIDDEN);
    zzz[i] = lv_label_create(page);
    lv_label_set_text(zzz[i], i == 1 ? "Z" : "z");
    lv_obj_set_style_text_font(zzz[i], i == 1 ? &tr_20 : &tr_16, 0);
    lv_obj_set_style_text_color(zzz[i], lv_color_hex(0xA0C4FF), 0);
    lv_obj_add_flag(zzz[i], LV_OBJ_FLAG_HIDDEN);
  }

  bubble = lv_label_create(page);
  lv_obj_set_style_bg_color(bubble, lv_color_hex(0xF8F9FA), 0);
  lv_obj_set_style_bg_opa(bubble, LV_OPA_COVER, 0);
  lv_obj_set_style_text_color(bubble, lv_color_hex(0x1F2933), 0);
  lv_obj_set_style_radius(bubble, 10, 0);
  lv_obj_set_style_pad_hor(bubble, 8, 0);
  lv_obj_set_style_pad_ver(bubble, 3, 0);
  lv_obj_set_style_max_width(bubble, 170, 0);
  lv_label_set_long_mode(bubble, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(bubble, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(bubble, LV_ALIGN_CENTER, 0, -62);
  lv_obj_add_flag(bubble, LV_OBJ_FLAG_HIDDEN);

  actionButton("Ye", -62, 82, onFeed);
  actionButton("Oyna", 0, 96, onPlay);
  sleepBtnLabel = actionButton(st.asleep ? "Uyan" : "Uyu", 62, 82, onSleep);

  refreshStatic();
  nextChatter = millis() + 8000;
  lv_timer_create(frameTimer, 33, nullptr);
}

void onMessage(const String& key, const String& value) {
  if (key == "PLAY") {
    musicPlaying = value == "1";
  } else if (key == "IDLE") {
    pcIdleSec = value.toInt();
  } else if (key == "TIME" && !timeApplied && clock_::known()) {
    timeApplied = true;
    uint32_t now = clock_::now();
    if (st.last) {
      // kart kapalıyken geçen süre (açılıştan önceki boşluk), en fazla 3 gün
      int64_t gap = (int64_t)(now - clock_::uptimeSec()) - (int64_t)st.last;
      if (gap > 60) {
        float hours = fminf(gap / 3600.0f, 72);
        decay(hours, true);
        if (hours > 3) say("Seni özledim!", 3500);
      }
    }
    if (!st.born) st.born = now;
    refreshStatic();
    save();
  }
}

void appLoop() {
  static uint32_t lastTick = 0;
  uint32_t now = millis();
  if (now - lastTick < 1000) return;
  float hours = (now - lastTick) / 3600000.0f;
  if (lastTick == 0) hours = 0;
  lastTick = now;

  decay(hours, false);

  // otomatik uyku / uyanma
  if (!st.asleep && st.enerji < 8) {
    setAsleep(true);
    say("Bayılıyorum... Zzz");
  } else if (st.asleep && st.enerji >= 100 && !autoSlept) {
    setAsleep(false);
    say("Dinlendim!");
  }
  if (!st.asleep && pcIdleSec > 600) {
    setAsleep(true);
    autoSlept = true;
  } else if (st.asleep && autoSlept && pcIdleSec < 5) {
    setAsleep(false);
    say("Geldin! Günaydın!");
  }

  if (isActivePage(page)) {
    refreshStatic();
    chatter();
  }

  if ((dirty && now - dirtySince > 3000) || now - lastSaveMs > 60000) save();
}

}  // namespace

// Sallama olayını zar sayfası dağıtıyor; Pıtır görünürken başı döner:
namespace pet {
bool handleShake() {
  if (!isActivePage(page) || st.asleep) return false;
  st.mutlu = clampf(st.mutlu - 3, 0, 100);
  startAction(DIZZY);
  say("Başım döndüüü!", 1800);
  markDirty();
  return true;
}
}  // namespace pet

extern const App PET_APP = {"Pıtır", create, onMessage, appLoop};
