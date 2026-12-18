// PC'den gelen gerçek saat (kartta pilli saat yok).
#pragma once
#include <Arduino.h>

namespace clock_ {

void set(uint32_t unixUtc, int32_t utcOffsetSec);  // TIME mesajı ile
bool known();                                      // saat en az bir kez geldi mi
uint32_t now();                                    // unix (UTC), bilinmiyorsa 0
int localHour();                                   // 0-23, bilinmiyorsa -1
uint32_t uptimeSec();

}  // namespace clock_
