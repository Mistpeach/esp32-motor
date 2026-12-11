#pragma once
#include <Arduino.h>

class PwmOut {
 public:
  bool begin();
  void writeDuty(uint32_t duty);
  uint32_t maxDuty() const { return maxDuty_; }
  uint8_t resolution() const { return resolution_; }
  bool ok() const { return ok_; }

 private:
  bool ok_ = false;
  uint8_t resolution_ = 10;
  uint32_t maxDuty_ = 1023;
};
