// QMI8658 6 eksen IMU (sadece ivmeölçer kullanılıyor) + sallama algılama
#pragma once
#include <Arduino.h>
#include <Wire.h>

namespace imu {

bool begin(TwoWire& wire);              // sensör bulunduysa true
bool available();
bool readAccel(float& x, float& y, float& z);  // birim: g
void update();                          // loop() içinde çağır (~50 Hz örnekler)
bool takeShake();                       // son çağrıdan beri sallandıysa bir kez true döner

// Ekran koordinatında yerçekimi yönü (x sağ, y aşağı), birim: g.
// Cihaz masada düz yatıyorsa ~(0,0) olur. Son okunan değeri döner (ucuz, her çekirdekten okunabilir).
void screenGravity(float& gx, float& gy);

}  // namespace imu
