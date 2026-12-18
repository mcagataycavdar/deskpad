#include "imu.h"

namespace imu {

static TwoWire* wire = nullptr;
static uint8_t addr = 0;

static constexpr uint8_t REG_WHO_AM_I = 0x00;
static constexpr uint8_t REG_CTRL1 = 0x02;
static constexpr uint8_t REG_CTRL2 = 0x03;
static constexpr uint8_t REG_CTRL7 = 0x08;
static constexpr uint8_t REG_AX_L = 0x35;
static constexpr float LSB_PER_G = 4096.0f;  // ±8g

static uint32_t lastSampleMs = 0;
static uint32_t lastJoltMs = 0;
static uint32_t lastShakeMs = 0;
static int jolts = 0;
static bool shakePending = false;
static volatile float lastX = 0, lastY = 0, lastZ = 1;

// Sensör ekseni -> ekran ekseni eşlemesi. Kum ters akarsa sadece bunları değiştir.
// (FLIP_180 ile ekran döndürüldüğü için her iki eksen de ters çevrilmiş durumda.)
// Test sonucu: sensör ekrana göre 90° dönük monte edilmiş -> eksenler yer değiştiriyor.
static constexpr bool AXIS_SWAP = true;
static constexpr float SIGN_X = -1.0f;
static constexpr float SIGN_Y = 1.0f;

static bool writeReg(uint8_t reg, uint8_t val) {
  wire->beginTransmission(addr);
  wire->write(reg);
  wire->write(val);
  return wire->endTransmission() == 0;
}

static bool readRegs(uint8_t reg, uint8_t* buf, size_t n) {
  wire->beginTransmission(addr);
  wire->write(reg);
  if (wire->endTransmission(false) != 0) return false;
  if (wire->requestFrom((int)addr, (int)n) != (int)n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = wire->read();
  return true;
}

bool begin(TwoWire& w) {
  wire = &w;
  const uint8_t candidates[] = {0x6B, 0x6A};
  for (uint8_t a : candidates) {
    addr = a;
    uint8_t id = 0;
    if (readRegs(REG_WHO_AM_I, &id, 1) && id == 0x05) {
      writeReg(REG_CTRL1, 0x40);  // adres otomatik artış, little-endian
      writeReg(REG_CTRL2, 0x25);  // ivme: ±8g, ~250 Hz
      writeReg(REG_CTRL7, 0x01);  // ivmeölçeri aç
      delay(10);
      return true;
    }
  }
  addr = 0;
  return false;
}

bool available() { return addr != 0; }

bool readAccel(float& x, float& y, float& z) {
  if (!addr) return false;
  uint8_t d[6];
  if (!readRegs(REG_AX_L, d, 6)) return false;
  x = (int16_t)(d[0] | (d[1] << 8)) / LSB_PER_G;
  y = (int16_t)(d[2] | (d[3] << 8)) / LSB_PER_G;
  z = (int16_t)(d[4] | (d[5] << 8)) / LSB_PER_G;
  return true;
}

void update() {
  if (!addr) return;
  uint32_t now = millis();
  if (now - lastSampleMs < 20) return;
  lastSampleMs = now;

  float x, y, z;
  if (!readAccel(x, y, z)) return;
  lastX = x;
  lastY = y;
  lastZ = z;
  float dev = fabsf(sqrtf(x * x + y * y + z * z) - 1.0f);  // yerçekiminden sapma

  if (now - lastJoltMs > 600) jolts = 0;
  if (dev > 1.1f && now - lastJoltMs > 80) {  // sert hareket
    jolts++;
    lastJoltMs = now;
  }
  // 600 ms içinde en az 2 sarsıntı = sallama (tek tıklamayı saymaz)
  if (jolts >= 2 && now - lastShakeMs > 1500) {
    shakePending = true;
    lastShakeMs = now;
    jolts = 0;
  }
}

void screenGravity(float& gx, float& gy) {
  float ax = AXIS_SWAP ? lastY : lastX;
  float ay = AXIS_SWAP ? lastX : lastY;
  gx = SIGN_X * ax;
  gy = SIGN_Y * ay;
}

bool takeShake() {
  bool s = shakePending;
  shakePending = false;
  return s;
}

}  // namespace imu
