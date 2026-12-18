#include "eye.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <lvgl.h>

#include "eye_render.h"
#include "imu.h"

namespace eye {

static lv_obj_t* canvas = nullptr;
static lv_color_t* fb = nullptr;
static lv_timer_t* timer = nullptr;
static bool isActive = false;
static bool ready = false;

static eyer::State st;
static uint32_t shownAt = 0, lastMs = 0;
static float targetX = 0, targetY = 0;
static uint32_t nextSaccade = 0, nextBlink = 0, blinkStart = 0, nextTwitch = 0, twitchStart = 0;
static bool doubleBlink = false;
static float anger = 0;
static float pupilTarget = 14;
static uint32_t nextPupilChange = 0;

static float frand(float a, float b) { return a + (b - a) * (random(0, 10001) / 10000.0f); }

static void update() {
  uint32_t now = millis();
  float dt = (now - lastMs) / 1000.0f;
  if (dt > 0.1f) dt = 0.1f;
  lastMs = now;
  float t = (now - shownAt) / 1000.0f;

  // --- bakış: ani sıçramalar (sakkad) + cihazın eğimine doğru çekim
  if (now > nextSaccade) {
    float r = frand(0, 1) < 0.25f ? 0 : 44;  // bazen tam sana bakar
    float a = frand(0, 6.283f);
    targetX = cosf(a) * r * frand(0.4f, 1.0f);
    targetY = sinf(a) * r * 0.6f * frand(0.4f, 1.0f);
    nextSaccade = now + (uint32_t)frand(600, 3200);
  }
  float gx, gy;
  imu::screenGravity(gx, gy);
  float tx = targetX + gx * 18, ty = targetY + gy * 14;
  float k = dt * 16 > 1 ? 1 : dt * 16;
  st.lookX += (tx - st.lookX) * k + frand(-0.4f, 0.4f);  // mikro titreşim
  st.lookY += (ty - st.lookY) * k + frand(-0.4f, 0.4f);

  // --- göz kapakları: ilk açılışta yavaşça aralanır, sonra kırpma
  float open = 1.0f;
  if (t < 1.6f) open = powf(t / 1.6f, 1.8f);
  if (now > nextBlink) {
    blinkStart = now;
    doubleBlink = frand(0, 1) < 0.18f;
    nextBlink = now + (uint32_t)frand(2500, 6500);
  }
  uint32_t bt = now - blinkStart;
  uint32_t blinkLen = doubleBlink ? 420 : 190;
  if (bt < blinkLen) {
    float p = (bt % 190) / 190.0f;
    if (!doubleBlink || bt < 380) open = fminf(open, fabsf(p * 2 - 1));
  }

  // --- göz bebeği: yavaşça nefes alır, ara sıra aniden büyür/küçülür
  if (now > nextPupilChange) {
    pupilTarget = frand(0, 1) < 0.2f ? frand(24, 32) : frand(9, 17);
    nextPupilChange = now + (uint32_t)frand(1500, 5000);
  }
  float pt = pupilTarget + sinf(t * 1.3f) * 2.5f;

  // --- öfke (sallama): kısık göz, ince bebek, kanlanma
  anger -= dt * 0.25f;
  if (anger < 0) anger = 0;
  if (anger > 0) {
    pt = pt * (1 - anger) + 4 * anger;
    open = fminf(open, 1.0f - 0.38f * anger);
  }
  st.pupil += (pt - st.pupil) * (dt * 8 > 1 ? 1 : dt * 8);
  st.anger = anger;

  // --- seğirme: birden titrer, kapaklar çırpınır
  if (now > nextTwitch) {
    twitchStart = now;
    nextTwitch = now + (uint32_t)frand(9000, 22000);
  }
  uint32_t tw = now - twitchStart;
  if (tw < 450 || anger > 0.6f) {
    float amp = tw < 450 ? 5 : 3 * anger;
    st.jitterX = (int)frand(-amp, amp);
    st.jitterY = (int)frand(-amp, amp);
    if (tw < 450) {
      open = fminf(open, 0.75f + 0.25f * sinf(tw * 0.09f));
      st.pupil += frand(-3, 3);
    }
  } else {
    st.jitterX = st.jitterY = 0;
  }
  st.open = open;
}

static void frame(lv_timer_t*) {
  if (!isActive || !ready) return;
  update();
  eyer::render(fb, st);
  lv_obj_invalidate(canvas);
}

void begin() {
  fb = (lv_color_t*)heap_caps_malloc(eyer::S * eyer::S * sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  ready = fb && eyer::init();
  canvas = lv_canvas_create(lv_layer_top());
  if (ready) lv_canvas_set_buffer(canvas, fb, eyer::S, eyer::S, LV_IMG_CF_TRUE_COLOR);
  lv_obj_center(canvas);
  lv_obj_add_flag(canvas, LV_OBJ_FLAG_HIDDEN);
  timer = lv_timer_create(frame, 30, nullptr);
}

bool active() { return isActive; }

void show() {
  if (!ready || isActive) return;
  isActive = true;
  shownAt = lastMs = millis();
  st = eyer::State();
  st.open = 0;
  anger = 0;
  nextSaccade = shownAt + 1800;
  nextBlink = shownAt + 3500;
  nextTwitch = shownAt + (uint32_t)frand(6000, 12000);
  eyer::render(fb, st);
  lv_obj_clear_flag(canvas, LV_OBJ_FLAG_HIDDEN);
}

void hide() {
  if (!isActive) return;
  isActive = false;
  lv_obj_add_flag(canvas, LV_OBJ_FLAG_HIDDEN);
}

void provoke() {
  anger = 1.0f;
  twitchStart = millis();
}

}  // namespace eye
