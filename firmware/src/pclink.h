// PC ile satır tabanlı protokol: her satır "ANAHTAR:DEGER\n"
// İki kanal: USB (seri) ve Wi-Fi (TCP). Gönderilen her şey ikisine de gider.
#pragma once
#include <Arduino.h>

namespace pclink {

using Handler = void (*)(const String& key, const String& value);

enum Link { NONE = 0, USB = 1, WIFI = 2 };

void begin();
void poll(Handler handler);                       // gelen satırları handler'a dağıtır
void send(const char* key, const String& value);  // "key:value\n" -> USB + Wi-Fi
void sendUsbOnly(const char* key, const String& value);
bool connected();                                 // son 3 sn içinde PC'den veri geldi mi
Link link();                                      // en son hangi kanaldan konuşuldu
bool lastFromUsb();                               // şu an işlenen satır USB'den mi geldi

}  // namespace pclink
