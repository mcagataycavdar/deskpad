#include "net.h"

#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <lvgl.h>
#include <time.h>

#include "clock.h"
#include "mbedtls/md.h"

namespace net {

static Preferences prefs;
static String wifiSsid, wifiPass, token;
static WiFiServer server(TCP_PORT);
static WiFiClient client;
static WiFiUDP udp;
static bool servicesUp = false;
static bool ntpApplied = false;
static uint32_t lastBeacon = 0;
static lv_obj_t* otaLabel = nullptr;

static String randomHex(int bytes) {
  static const char* HEX_CHARS = "0123456789abcdef";
  String s;
  for (int i = 0; i < bytes; i++) {
    uint8_t b = esp_random() & 0xFF;
    s += HEX_CHARS[b >> 4];
    s += HEX_CHARS[b & 15];
  }
  return s;
}

static void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);  // güç tasarrufu kapalı: paketler gecikmesin (masa cihazı)
  WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
}

void begin() {
  prefs.begin("net", false);
  wifiSsid = prefs.getString("ssid", "");
  wifiPass = prefs.getString("pass", "");
  token = prefs.getString("tok", "");
  if (wifiSsid.length()) connectWifi();
}

String setCredentials(const String& s, const String& p) {
  wifiSsid = s;
  wifiPass = p;
  if (!token.length()) token = randomHex(16);
  prefs.putString("ssid", wifiSsid);
  prefs.putString("pass", wifiPass);
  prefs.putString("tok", token);
  WiFi.disconnect();
  connectWifi();
  return token;
}

bool configured() { return wifiSsid.length() > 0; }
bool connected() { return WiFi.status() == WL_CONNECTED; }
String ssid() { return wifiSsid; }
String ip() { return connected() ? WiFi.localIP().toString() : String(); }
int rssi() { return connected() ? WiFi.RSSI() : 0; }

// ---- OTA ekranı
static void otaShow(const char* text) {
  if (!otaLabel) {
    otaLabel = lv_label_create(lv_layer_top());
    lv_obj_set_style_bg_color(otaLabel, lv_color_hex(0x111827), 0);
    lv_obj_set_style_bg_opa(otaLabel, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(otaLabel, lv_color_white(), 0);
    lv_obj_set_style_pad_all(otaLabel, 10, 0);
    lv_obj_set_style_radius(otaLabel, 12, 0);
    lv_obj_center(otaLabel);
  }
  lv_label_set_text(otaLabel, text);
  lv_obj_clear_flag(otaLabel, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(otaLabel);
  lv_refr_now(nullptr);
}

static void startServices() {
  server.begin();
  server.setNoDelay(true);
  MDNS.begin(HOSTNAME);
  udp.begin(BEACON_PORT + 1);

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([]() { otaShow("Güncelleniyor...\n0%"); });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    static int lastPct = -1;
    int pct = total ? (int)(done * 100ULL / total) : 0;
    if (pct / 5 != lastPct / 5) {
      lastPct = pct;
      char buf[40];
      snprintf(buf, sizeof(buf), "Güncelleniyor...\n%d%%", pct);
      otaShow(buf);
    }
  });
  ArduinoOTA.onEnd([]() { otaShow("Tamam, yeniden başlıyor"); });
  ArduinoOTA.onError([](ota_error_t) { otaShow("Güncelleme hatası"); });
  ArduinoOTA.begin();

  // Türkiye saati (sabit UTC+3). PC ajanı bağlanırsa kendi saatini de gönderir.
  configTzTime("<+03>-3", "pool.ntp.org", "time.google.com");
  servicesUp = true;
}

void loop() {
  if (!connected()) return;
  if (!servicesUp) startServices();
  ArduinoOTA.handle();

  if (server.hasClient()) {
    WiFiClient incoming = server.available();
    if (client && client.connected()) client.stop();  // tek istemci: yeni gelen kazanır
    client = incoming;
    client.setNoDelay(true);
  }

  // Ajan bağlı değilse kendimizi ağa duyur
  if (!clientConnected() && millis() - lastBeacon > 2000) {
    lastBeacon = millis();
    String msg = String("DESKPAD ") + ip() + " " + TCP_PORT;
    udp.beginPacket(IPAddress(255, 255, 255, 255), BEACON_PORT);
    udp.print(msg);
    udp.endPacket();
  }

  if (!ntpApplied && !clock_::known()) {
    time_t now = time(nullptr);
    if (now > 1700000000) {
      clock_::set((uint32_t)now, 3 * 3600);
      ntpApplied = true;
    }
  }
}

bool clientConnected() { return client && client.connected(); }

int read() {
  if (!clientConnected() || !client.available()) return -1;
  return client.read();
}

void write(const String& line) {
  if (clientConnected()) client.print(line);
}

void answerAuth(const String& nonce) {
  if (!token.length()) return;
  uint8_t out[32];
  mbedtls_md_context_t ctx;
  mbedtls_md_init(&ctx);
  mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
  mbedtls_md_hmac_starts(&ctx, (const unsigned char*)token.c_str(), token.length());
  mbedtls_md_hmac_update(&ctx, (const unsigned char*)nonce.c_str(), nonce.length());
  mbedtls_md_hmac_finish(&ctx, out);
  mbedtls_md_free(&ctx);
  static const char* HEX_CHARS = "0123456789abcdef";
  String hex;
  for (uint8_t b : out) {
    hex += HEX_CHARS[b >> 4];
    hex += HEX_CHARS[b & 15];
  }
  write("AUTHR:" + hex + "\n");
}

}  // namespace net
