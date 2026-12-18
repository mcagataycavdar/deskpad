// DeskPad - Waveshare ESP32-S3-Touch-LCD-1.28(-B)
#include <Arduino.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <lvgl.h>

#include "app.h"
#include "clock.h"
#include "cst816s.h"
#include "eye.h"
#include "net.h"
#include <Preferences.h>
#include "imu.h"
#include "pclink.h"

// ---- Pinler (Waveshare wiki) ----
static constexpr int PIN_BACKLIGHT = 2;
static constexpr int PIN_I2C_SDA = 6;   // dokunmatik + IMU ortak
static constexpr int PIN_I2C_SCL = 7;
static constexpr int PIN_TP_RST = 13;

static constexpr int SCREEN = 240;
static constexpr int BL_CHANNEL = 0;
static int blActive = 200;                 // 0-255, Ayarlar sayfasından değişir (NVS'te saklanır)
static constexpr int BL_DIM = 15;
static constexpr uint32_t SAVER_AFTER_MS = 60000;      // 1 dk dokunulmazsa canavar gözü
static constexpr uint32_t DIM_AFTER_MS = 30UL * 60000;  // 30 dk sonra ekran kısılır
static constexpr bool FLIP_180 = true;     // ekranı ve dokunmatiği 180° çevir

// ---- Uygulamalar (ekranda soldan sağa bu sırayla) ----
extern const App MEDIA_APP;
extern const App MIXER_APP;
extern const App SHORTCUTS_APP;
extern const App SYSTEM_APP;
extern const App DICE_APP;
extern const App SAND_APP;
extern const App PET_APP;
extern const App SETTINGS_APP;
static const App* APPS[] = {
    &MEDIA_APP,
    &PET_APP,
    &MIXER_APP,
    &SHORTCUTS_APP,
    &SYSTEM_APP,
    &DICE_APP,
    &SAND_APP,
    &SETTINGS_APP,
};
static constexpr size_t APP_COUNT = sizeof(APPS) / sizeof(APPS[0]);

// ---- Donanım / LVGL ----
static TFT_eSPI tft;
static CST816S touch;
static lv_disp_draw_buf_t drawBuf;
static constexpr int BUF_LINES = 48;
static lv_color_t buf1[SCREEN * BUF_LINES];  // iç RAM (DMA erişebilir)
static lv_color_t buf2[SCREEN * BUF_LINES];
static lv_obj_t* tileview = nullptr;
static lv_obj_t* pages[APP_COUNT];
static size_t currentPage = 0;
static lv_indev_t* touchIndev = nullptr;
static lv_obj_t* toast = nullptr;

// ---- Kaydırma (swipe) algılama ----
// LVGL'in kendi kaydırması butonlar/halkalarla dokunuşu paylaştığı için kapalı.
// Hızlı yatay hareketi burada kendimiz algılayıp sayfa değiştiriyoruz.
static constexpr int SWIPE_MIN_DX = 45;          // piksel
static constexpr uint32_t SWIPE_MAX_MS = 700;    // bu süreden yavaş hareket = sürükleme, swipe değil
static bool swipeBlocked = false;                // halka/kaydırıcı tutuluyorken true
static bool touchDown = false;
static bool swallowTouch = false;                // swipe algılandı, parmak kalkana kadar LVGL'e "bırakıldı" de
static int startX = 0, startY = 0;
static uint32_t startMs = 0;

static void goToPage(size_t idx, bool showToast = true) {
  currentPage = idx % APP_COUNT;
  lv_obj_set_tile(tileview, pages[currentPage], LV_ANIM_ON);
  if (!showToast || !toast) return;
  lv_label_set_text_fmt(toast, "%u/%u  %s", (unsigned)(currentPage + 1), (unsigned)APP_COUNT,
                        APPS[currentPage]->name);
  lv_obj_clear_flag(toast, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_opa(toast, LV_OPA_COVER, 0);
  lv_obj_fade_out(toast, 300, 900);
}

// ---- ui yardımcıları ----
namespace ui {

void setSwipeEnabled(bool enabled) { swipeBlocked = !enabled; }

static void swipeGuardCb(lv_event_t* e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) setSwipeEnabled(false);
  else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) setSwipeEnabled(true);
}

void attachSwipeGuard(lv_obj_t* obj) {
  lv_obj_add_event_cb(obj, swipeGuardCb, LV_EVENT_ALL, nullptr);
}

bool isActivePage(lv_obj_t* page) { return pages[currentPage] == page; }

bool overlayActive() { return eye::active(); }

static Preferences uiPrefs;
int brightness() { return blActive; }
void setBrightness(int level) {
  blActive = constrain(level, 10, 255);
  uiPrefs.putInt("bl", blActive);
}

void showPage(lv_obj_t* page) {
  for (size_t i = 0; i < APP_COUNT; i++)
    if (pages[i] == page) goToPage(i);
}

lv_obj_t* makeTitle(lv_obj_t* page, const char* text) {
  lv_obj_t* l = lv_label_create(page);
  lv_label_set_text(l, text);
  lv_obj_set_style_text_font(l, &tr_14, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(COLOR_DIM), 0);
  lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 14);
  return l;
}

int split(const String& s, char sep, String* out, int max) {
  int n = 0, start = 0;
  while (n < max) {
    int idx = (n == max - 1) ? -1 : s.indexOf(sep, start);  // son parça kalan her şeyi alır
    if (idx < 0) {
      out[n++] = s.substring(start);
      break;
    }
    out[n++] = s.substring(start, idx);
    start = idx + 1;
  }
  return n;
}

}  // namespace ui

// DMA ile gönderim: bir tampon ekrana akarken LVGL diğerine çizer.
static void flushCb(lv_disp_drv_t* drv, const lv_area_t* a, lv_color_t* px) {
  uint32_t w = a->x2 - a->x1 + 1;
  uint32_t h = a->y2 - a->y1 + 1;
  if (tft.dmaBusy()) tft.dmaWait();  // önceki aktarım bitsin
  tft.pushImageDMA(a->x1, a->y1, w, h, reinterpret_cast<uint16_t*>(&px->full));
  lv_disp_flush_ready(drv);
}

static void touchCb(lv_indev_drv_t*, lv_indev_data_t* data) {
  uint16_t x, y;
  if (!touch.read(x, y)) {
    touchDown = false;
    swallowTouch = false;
    data->state = LV_INDEV_STATE_REL;
    return;
  }
  if (FLIP_180) {
    x = SCREEN - 1 - x;
    y = SCREEN - 1 - y;
  }
  data->point.x = x;
  data->point.y = y;

  // Ekran koruyucu açıksa: dokunuş sadece onu kapatır
  if (eye::active()) {
    eye::hide();
    lv_disp_trig_activity(nullptr);
    touchDown = true;
    swallowTouch = true;
  }

  if (!touchDown) {  // yeni dokunuş
    touchDown = true;
    startX = x;
    startY = y;
    startMs = millis();
  }

  if (!swallowTouch && !swipeBlocked && millis() - startMs < SWIPE_MAX_MS) {
    int dx = (int)x - startX;
    int dy = (int)y - startY;
    if (abs(dx) > SWIPE_MIN_DX && abs(dx) > 2 * abs(dy)) {
      // Parmak sola giderse sağdaki sayfa gelir (döngüsel)
      goToPage(dx < 0 ? currentPage + 1 : currentPage + APP_COUNT - 1);
      swallowTouch = true;
      lv_indev_reset(touchIndev, nullptr);  // basılı nesne tıklanmış sayılmasın
    }
  }
  data->state = swallowTouch ? LV_INDEV_STATE_REL : LV_INDEV_STATE_PR;
}

static void onPcMessage(const String& key, const String& value) {
  if (key == "WIFI") {  // ssid|şifre  — güvenlik: sadece USB kablosundan kabul edilir
    if (!pclink::lastFromUsb()) return;
    String p[2];
    if (ui::split(value, '|', p, 2) < 2 || p[0].length() == 0) return;
    String token = net::setCredentials(p[0], p[1]);
    pclink::sendUsbOnly("WIFIOK", token);
    return;
  }
  if (key == "TIME") {  // unix|utcOffset
    int sep = value.indexOf('|');
    if (sep > 0) clock_::set((uint32_t)value.substring(0, sep).toInt(), value.substring(sep + 1).toInt());
  }
  for (auto* app : APPS)
    if (app->onMessage) app->onMessage(key, value);
}

static void setBacklight(int level) {
  static int current = -1;
  if (level == current) return;
  current = level;
  ledcWrite(BL_CHANNEL, level);
}

void setup() {
  ui::uiPrefs.begin("ui", false);
  blActive = ui::uiPrefs.getInt("bl", 200);
  ledcSetup(BL_CHANNEL, 5000, 8);
  ledcAttachPin(PIN_BACKLIGHT, BL_CHANNEL);
  setBacklight(0);

  tft.begin();
  tft.setRotation(FLIP_180 ? 2 : 0);
  tft.fillScreen(TFT_BLACK);
  tft.initDMA();
  tft.startWrite();  // ekran sadece bizim: SPI işlemi açık kalsın (DMA için)

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  touch.begin(Wire, PIN_TP_RST);
  imu::begin(Wire);
  randomSeed(esp_random());

  lv_init();
  lv_disp_draw_buf_init(&drawBuf, buf1, buf2, SCREEN * BUF_LINES);

  static lv_disp_drv_t dispDrv;
  lv_disp_drv_init(&dispDrv);
  dispDrv.hor_res = SCREEN;
  dispDrv.ver_res = SCREEN;
  dispDrv.flush_cb = flushCb;
  dispDrv.draw_buf = &drawBuf;
  lv_disp_drv_register(&dispDrv);

  static lv_indev_drv_t indevDrv;
  lv_indev_drv_init(&indevDrv);
  indevDrv.type = LV_INDEV_TYPE_POINTER;
  indevDrv.read_cb = touchCb;
  touchIndev = lv_indev_drv_register(&indevDrv);

  // Koyu tema + sayfalar
  lv_obj_t* scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
  lv_obj_set_style_text_color(scr, lv_color_white(), 0);

  tileview = lv_tileview_create(scr);
  lv_obj_set_style_bg_opa(tileview, LV_OPA_TRANSP, 0);
  lv_obj_set_scrollbar_mode(tileview, LV_SCROLLBAR_MODE_OFF);

  for (size_t i = 0; i < APP_COUNT; i++) {
    uint8_t dir = LV_DIR_NONE;
    if (i > 0) dir |= LV_DIR_LEFT;
    if (i + 1 < APP_COUNT) dir |= LV_DIR_RIGHT;
    lv_obj_t* page = lv_tileview_add_tile(tileview, i, 0, dir);
    lv_obj_set_scrollbar_mode(page, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    pages[i] = page;
    APPS[i]->create(page);
  }
  lv_obj_clear_flag(tileview, LV_OBJ_FLAG_SCROLLABLE);  // sayfa geçişini swipe algılayıcı yapıyor

  // Sayfa adı bildirimi (her şeyin üstünde)
  toast = lv_label_create(lv_layer_top());
  lv_obj_set_style_text_font(toast, &tr_16, 0);
  lv_obj_set_style_text_color(toast, lv_color_white(), 0);
  lv_obj_set_style_bg_color(toast, lv_color_hex(0x111827), 0);
  lv_obj_set_style_bg_opa(toast, LV_OPA_80, 0);
  lv_obj_set_style_radius(toast, 14, 0);
  lv_obj_set_style_pad_hor(toast, 14, 0);
  lv_obj_set_style_pad_ver(toast, 6, 0);
  lv_obj_align(toast, LV_ALIGN_CENTER, 0, -40);
  lv_obj_add_flag(toast, LV_OBJ_FLAG_HIDDEN);

  eye::begin();
  net::begin();

  pclink::begin();
  pclink::send("INFO", imu::available() ? "IMU bulundu" : "IMU bulunamadi");
  lv_timer_handler();
  setBacklight(blActive);
}

void loop() {
  net::loop();
  pclink::poll(onPcMessage);
  imu::update();
  if (eye::active() && imu::takeShake()) eye::provoke();  // göz açıkken sallamak onu kızdırır
  for (auto* app : APPS)
    if (app->onLoop) app->onLoop();

  uint32_t idle = lv_disp_get_inactive_time(nullptr);
  if (!eye::active() && idle > SAVER_AFTER_MS) eye::show();
  setBacklight(idle > DIM_AFTER_MS ? BL_DIM : blActive);

  lv_timer_handler();
  delay(5);
}
