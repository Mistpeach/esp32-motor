#pragma once
#include <Arduino.h>
#include "config.h"
#include "pwm_out.h"

class RateGovernor {
 public:
  void begin(PwmOut* pwm);
  void setConfig(float maxSpm, float maxSafe, float dead);
  void setTargetSpm(float spm, uint32_t rampMs);
  void setTargetIntensity(float x, uint32_t rampMs);
  void stop(uint32_t rampMs);
  void halt();
  void estop();
  void clearEstop();
  void update(uint32_t nowMs);

  float currentSpm() const { return current_; }
  float targetSpm() const { return target_; }
  bool estopLatched() const { return latched_; }
  float maxSpm() const { return maxSpm_; }
  float maxSafe() const { return maxSafe_; }
  float deadZone() const { return dead_; }
  float minSpm() const { return minSpm_; }
  void setMaxSpm(float v);

  void testDuty(int percent, uint32_t durationMs);
  bool testActive() const { return testDuty_ >= 0; }

 private:
  void setTargetRaw(float spm, uint32_t rampMs);
  uint32_t spmToDuty(float spm) const;
  void writeCurrent();

  PwmOut* pwm_ = nullptr;
  float target_ = 0.0f;
  float current_ = 0.0f;
  float maxSpm_ = DEFAULT_MAX_SPM;
  float minSpm_ = DEFAULT_MIN_SPM;
  float maxSafe_ = DEFAULT_MAX_SAFE;
  float dead_ = DEFAULT_DEAD_ZONE;
  float accel_ = 200.0f;  // SPM per second
  bool latched_ = false;
  uint32_t lastMs_ = 0;
  int testDuty_ = -1;
  uint32_t testUntil_ = 0;
};
