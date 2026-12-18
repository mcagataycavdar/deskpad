// CST816S dokunmatik için minimal sürücü (I2C, polling).
#pragma once
#include <Arduino.h>
#include <Wire.h>

class CST816S {
public:
  void begin(TwoWire& wire, int rstPin, uint8_t addr = 0x15) {
    wire_ = &wire;
    addr_ = addr;
    if (rstPin >= 0) {
      pinMode(rstPin, OUTPUT);
      digitalWrite(rstPin, LOW);
      delay(10);
      digitalWrite(rstPin, HIGH);
      delay(50);
    }
    writeReg(0xFE, 0x01);  // otomatik uykuyu kapat (yoksa I2C'ye cevap vermeyi bırakıyor)
  }

  // Dokunma varsa true döner ve koordinatları yazar.
  bool read(uint16_t& x, uint16_t& y) {
    uint8_t d[5];
    if (!readRegs(0x02, d, sizeof(d))) return false;
    if ((d[0] & 0x0F) == 0) return false;  // parmak sayısı 0
    x = ((d[1] & 0x0F) << 8) | d[2];
    y = ((d[3] & 0x0F) << 8) | d[4];
    if (x > 239) x = 239;
    if (y > 239) y = 239;
    return true;
  }

private:
  TwoWire* wire_ = nullptr;
  uint8_t addr_ = 0x15;

  void writeReg(uint8_t reg, uint8_t val) {
    wire_->beginTransmission(addr_);
    wire_->write(reg);
    wire_->write(val);
    wire_->endTransmission();
  }

  bool readRegs(uint8_t reg, uint8_t* buf, size_t n) {
    wire_->beginTransmission(addr_);
    wire_->write(reg);
    if (wire_->endTransmission(false) != 0) return false;
    if (wire_->requestFrom((int)addr_, (int)n) != (int)n) return false;
    for (size_t i = 0; i < n; i++) buf[i] = wire_->read();
    return true;
  }
};
