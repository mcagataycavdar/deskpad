// Wi-Fi: PC ajanı ile TCP bağlantısı, UDP ile kendini duyurma, NTP saat, kablosuz güncelleme (OTA).
// Wi-Fi bilgileri sadece USB üzerinden ayarlanır (WIFI:ssid|şifre).
#pragma once
#include <Arduino.h>

namespace net {

constexpr uint16_t TCP_PORT = 3333;
constexpr uint16_t BEACON_PORT = 3334;
constexpr const char* HOSTNAME = "deskpad";
// OTA şifresi derlemede platformio.ini -> [ota] password (ota_secret.ini) üzerinden gelir.
#ifndef OTA_PASSWORD
#define OTA_PASSWORD "change-me"
#endif

void begin();
void loop();

// Kaydet ve bağlan; ajanın saklayacağı doğrulama anahtarını döner
String setCredentials(const String& ssid, const String& pass);

bool configured();
bool connected();
String ssid();
String ip();
int rssi();

bool clientConnected();
int read();                      // TCP'den bir bayt, yoksa -1
void write(const String& line);  // TCP istemcisine

// Ajanın "gerçekten DeskPad mi?" sorusuna HMAC-SHA256(anahtar, nonce) ile cevap
void answerAuth(const String& nonce);

}  // namespace net
