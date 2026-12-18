// Medya uygulaması: kenardaki halka = ses, ortaya dokun = sessiz,
// alttaki tuşlar = önceki / oynat-duraklat / sonraki, ortada çalan parça.
#include "../app.h"
#include "../pclink.h"

namespace {

using namespace ui;

lv_obj_t* arc;
lv_obj_t* pctLabel;
lv_obj_t* volIcon;
lv_obj_t* titleLabel;
lv_obj_t* artistLabel;
lv_obj_t* playIcon;
lv_obj_t* linkIcon;

int volume = 0;
bool muted = false;
bool playing = false;
bool dragging = false;
bool haveTrack = false;
int linkShown = -1;  // -1: henüz çizilmedi
uint32_t dragEndMs = 0;
uint32_t lastSendMs = 0;

void refreshVolume() {
  lv_label_set_text_fmt(pctLabel, "%d", volume);
  lv_label_set_text(volIcon, muted ? LV_SYMBOL_MUTE
                             : (volume < 40 ? LV_SYMBOL_VOLUME_MID : LV_SYMBOL_VOLUME_MAX));
  lv_obj_set_style_arc_color(arc, lv_color_hex(muted ? COLOR_MUTED : COLOR_ACCENT), LV_PART_INDICATOR);
  lv_obj_set_style_text_color(pctLabel, muted ? lv_color_hex(COLOR_MUTED) : lv_color_white(), 0);
}

void refreshPlay() {
  lv_label_set_text(playIcon, playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
}

void onArc(lv_event_t* e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) {
    dragging = true;
    ui::setSwipeEnabled(false);
  } else if (code == LV_EVENT_VALUE_CHANGED) {
    volume = lv_arc_get_value(arc);
    refreshVolume();
    if (millis() - lastSendMs > 40) {  // PC'yi boğmamak için ~25 Hz
      pclink::send("VOL", String(volume));
      lastSendMs = millis();
    }
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    dragging = false;
    dragEndMs = millis();
    ui::setSwipeEnabled(true);
    pclink::send("VOL", String(volume));  // son değer kesin gitsin
  }
}

void onMuteClick(lv_event_t*) {
  muted = !muted;  // anında tepki; PC doğru durumu zaten geri yollayacak
  refreshVolume();
  pclink::send("MUTE", "TOGGLE");
}

void onMediaClick(lv_event_t* e) {
  const char* cmd = static_cast<const char*>(lv_event_get_user_data(e));
  if (strcmp(cmd, "PLAYPAUSE") == 0) {
    playing = !playing;
    refreshPlay();
  }
  pclink::send("MEDIA", cmd);
}

lv_obj_t* makeRoundBtn(lv_obj_t* parent, const char* symbol, lv_coord_t size,
                       lv_coord_t x, lv_coord_t y, const char* cmd) {
  lv_obj_t* b = lv_btn_create(parent);
  lv_obj_set_size(b, size, size);
  lv_obj_align(b, LV_ALIGN_CENTER, x, y);
  lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(COLOR_TRACK), 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(COLOR_ACCENT), LV_STATE_PRESSED);
  lv_obj_t* l = lv_label_create(b);
  lv_label_set_text(l, symbol);
  lv_obj_center(l);
  lv_obj_add_event_cb(b, onMediaClick, LV_EVENT_CLICKED, (void*)cmd);
  return l;
}

void create(lv_obj_t* page) {
  // Ses halkası (270 derece, alt kısım açık)
  arc = lv_arc_create(page);
  lv_obj_set_size(arc, 226, 226);
  lv_obj_center(arc);
  lv_arc_set_rotation(arc, 135);
  lv_arc_set_bg_angles(arc, 0, 270);
  lv_arc_set_range(arc, 0, 100);
  lv_arc_set_value(arc, 0);
  lv_obj_set_style_arc_width(arc, 12, LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, 12, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, lv_color_hex(COLOR_TRACK), LV_PART_MAIN);
  lv_obj_set_style_bg_color(arc, lv_color_white(), LV_PART_KNOB);
  lv_obj_set_style_pad_all(arc, 3, LV_PART_KNOB);
  lv_obj_add_flag(arc, LV_OBJ_FLAG_ADV_HITTEST);  // sadece halkanın kendisi dokunuş alsın
  lv_obj_set_ext_click_area(arc, 8);
  lv_obj_add_event_cb(arc, onArc, LV_EVENT_ALL, nullptr);

  // Bağlantı göstergesi
  linkIcon = lv_label_create(page);
  lv_label_set_text(linkIcon, LV_SYMBOL_USB);
  lv_obj_align(linkIcon, LV_ALIGN_CENTER, 0, -84);

  // Orta alan: ikon + yüzde, dokununca sessiz
  lv_obj_t* muteBtn = lv_btn_create(page);
  lv_obj_set_size(muteBtn, 120, 76);
  lv_obj_align(muteBtn, LV_ALIGN_CENTER, 0, -30);
  lv_obj_set_style_bg_opa(muteBtn, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_opa(muteBtn, LV_OPA_20, LV_STATE_PRESSED);
  lv_obj_set_style_bg_color(muteBtn, lv_color_white(), LV_STATE_PRESSED);
  lv_obj_set_style_shadow_width(muteBtn, 0, 0);
  lv_obj_set_style_pad_all(muteBtn, 0, 0);
  lv_obj_set_style_radius(muteBtn, 16, 0);
  lv_obj_add_event_cb(muteBtn, onMuteClick, LV_EVENT_CLICKED, nullptr);

  volIcon = lv_label_create(muteBtn);
  lv_obj_set_style_text_font(volIcon, &lv_font_montserrat_20, 0);
  lv_obj_align(volIcon, LV_ALIGN_TOP_MID, 0, 2);

  pctLabel = lv_label_create(muteBtn);
  lv_obj_set_style_text_font(pctLabel, &lv_font_montserrat_40, 0);
  lv_obj_align(pctLabel, LV_ALIGN_BOTTOM_MID, 0, 0);

  // Çalan parça
  titleLabel = lv_label_create(page);
  lv_obj_set_width(titleLabel, 150);
  lv_label_set_long_mode(titleLabel, LV_LABEL_LONG_SCROLL_CIRCULAR);
  lv_obj_set_style_text_align(titleLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(titleLabel, &tr_16, 0);
  lv_obj_align(titleLabel, LV_ALIGN_CENTER, 0, 20);
  lv_label_set_text(titleLabel, "Bağlanıyor...");

  artistLabel = lv_label_create(page);
  lv_obj_set_width(artistLabel, 140);
  lv_label_set_long_mode(artistLabel, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(artistLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(artistLabel, lv_color_hex(COLOR_DIM), 0);
  lv_obj_align(artistLabel, LV_ALIGN_CENTER, 0, 40);

  // Medya tuşları (halkanın alt boşluğunda)
  makeRoundBtn(page, LV_SYMBOL_PREV, 38, -47, 82, "PREV");
  playIcon = makeRoundBtn(page, LV_SYMBOL_PLAY, 46, 0, 82, "PLAYPAUSE");
  makeRoundBtn(page, LV_SYMBOL_NEXT, 38, 47, 82, "NEXT");

  refreshVolume();
  refreshPlay();
}

void onMessage(const String& key, const String& value) {
  if (key == "VOL") {
    if (dragging || millis() - dragEndMs < 500) return;  // kullanıcı ile yarışma
    volume = constrain(value.toInt(), 0, 100);
    lv_arc_set_value(arc, volume);
    refreshVolume();
  } else if (key == "MUTE") {
    muted = (value == "1");
    refreshVolume();
  } else if (key == "PLAY") {
    playing = (value == "1");
    refreshPlay();
  } else if (key == "TRACK") {
    int sep = value.indexOf('|');
    String title = sep < 0 ? value : value.substring(0, sep);
    String artist = sep < 0 ? String() : value.substring(sep + 1);
    haveTrack = true;
    lv_label_set_text(titleLabel, title.length() ? title.c_str() : "Çalan yok");
    lv_label_set_text(artistLabel, artist.c_str());
  }
}

void appLoop() {
  static uint32_t lostSince = 0;
  int c = pclink::connected() ? 1 : 0;
  if (c != linkShown) {
    linkShown = c;
    lv_obj_set_style_text_color(linkIcon, lv_color_hex(c ? COLOR_ACCENT : COLOR_ERROR), 0);
    lostSince = c ? 0 : millis();
    if (c && !haveTrack) {
      lv_label_set_text(titleLabel, "DeskPad");
      lv_label_set_text(artistLabel, "");
    }
  }
  // Kısa kopmalarda şarkı bilgisini silme; 10 sn gelmezse "bağlı değil" de
  if (!c && lostSince && millis() - lostSince > 10000) {
    lostSince = 0;
    haveTrack = false;
    lv_label_set_text(titleLabel, "PC bağlı değil");
    lv_label_set_text(artistLabel, "Ajanı çalıştır");
  }
}

}  // namespace

extern const App MEDIA_APP = {"Medya", create, onMessage, appLoop};
