#include "rate_governor.h"
#include "config.h"

namespace {

// Bench-calibrated: SPM -> percent of full PWM duty.
// These are conservative defaults. Replace with measured values via serial `T`
// sweep and the procedure in firmware/README.md.
// 24 V loaded: 100% duty ~= 180 SPM (3 full cycles/s), 10% duty ~= start.
// Linear interpolation; replace with measured points when available.
const float CAL_SPM[] = {0.0f, 18.0f, 45.0f, 90.0f, 135.0f, 180.0f};
const float CAL_PCT[] = {0.0f, 10.0f, 25.0f, 50.0f,  75.0f, 100.0f};
const size_t CAL_N = sizeof(CAL_SPM) / sizeof(CAL_SPM[0]);

}  // namespace

void RateGovernor::begin(PwmOut* pwm) {
  pwm_ = pwm;
  target_ = 0.0f;
  current_ = 0.0f;
  latched_ = false;
  lastMs_ = millis();
  writeCurrent();
}

void RateGovernor::setConfig(float maxSpm, float maxSafe, float dead) {
  if (maxSpm < 10.0f) maxSpm = 10.0f;
  if (maxSpm > 300.0f) maxSpm = 300.0f;
  if (maxSafe < 0.05f) maxSafe = 0.05f;
  if (maxSafe > 1.0f) maxSafe = 1.0f;
  if (dead < 0.0f) dead = 0.0f;
  if (dead >= maxSafe) dead = maxSafe > 0.001f ? maxSafe - 0.001f : 0.0f;

  maxSpm_ = maxSpm;
  maxSafe_ = maxSafe;
  dead_ = dead;

  // A config change can lower the ceiling under the current target. Stop first;
  // the next N/R command will ramp to the new safe value.
  setTargetRaw(0.0f, 250);
}

void RateGovernor::setMaxSpm(float v) {
  setConfig(v, maxSafe_, dead_);
}

void RateGovernor::setTargetSpm(float spm, uint32_t rampMs) {
  if (latched_ || testDuty_ >= 0) return;

  if (spm < 0.0f) spm = 0.0f;
  float safeLimit = maxSpm_ * maxSafe_;
  if (spm > safeLimit) spm = safeLimit;

  // Below the configured dead zone, stop instead of crawling/stalling.
  if (spm > 0.0f && spm < maxSpm_ * dead_) spm = 0.0f;
  if (spm > 0.0f && spm < minSpm_) spm = 0.0f;

  setTargetRaw(spm, rampMs);
}

void RateGovernor::setTargetIntensity(float x, uint32_t rampMs) {
  if (latched_ || testDuty_ >= 0) return;
  if (x < 0.0f) x = 0.0f;
  if (x > 1.0f) x = 1.0f;
  if (x <= 0.0f) { setTargetRaw(0.0f, rampMs); return; }

  float eff = dead_ + (maxSafe_ - dead_) * x;
  if (eff < 0.0f) eff = 0.0f;
  if (eff > maxSafe_) eff = maxSafe_;
  setTargetRaw(maxSpm_ * eff, rampMs);
}

void RateGovernor::setTargetRaw(float spm, uint32_t rampMs) {
  if (spm < 0.0f) spm = 0.0f;
  if (spm > maxSpm_) spm = maxSpm_;
  target_ = spm;

  float delta = fabsf(target_ - current_);
  if (rampMs == 0) {
    accel_ = 600.0f;
  } else if (delta > 0.01f) {
    accel_ = delta / (rampMs / 1000.0f);
    if (accel_ < 20.0f) accel_ = 20.0f;
    if (accel_ > 600.0f) accel_ = 600.0f;
  }
}

void RateGovernor::stop(uint32_t rampMs) {
  setTargetSpm(0.0f, rampMs);
}

void RateGovernor::halt() {
  target_ = 0.0f;
  current_ = 0.0f;
  testDuty_ = -1;
  writeCurrent();
}

void RateGovernor::estop() {
  latched_ = true;
  halt();
}

void RateGovernor::clearEstop() {
  latched_ = false;
}

void RateGovernor::testDuty(int percent, uint32_t durationMs) {
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  testDuty_ = percent;
  testUntil_ = millis() + durationMs;
  target_ = 0.0f;
  current_ = 0.0f;
}

void RateGovernor::update(uint32_t nowMs) {
  if (testDuty_ >= 0) {
    if ((int32_t)(nowMs - testUntil_) >= 0) {
      testDuty_ = -1;
      writeCurrent();
    } else {
      uint32_t duty = (uint32_t)((float)pwm_->maxDuty() * (testDuty_ / 100.0f));
      pwm_->writeDuty(duty);
    }
    lastMs_ = nowMs;
    return;
  }

  if (latched_) {
    current_ = 0.0f;
    writeCurrent();
    lastMs_ = nowMs;
    return;
  }

  float dt = (nowMs - lastMs_) / 1000.0f;
  if (dt < 0.0f) dt = 0.0f;
  if (dt > 0.25f) dt = 0.25f;
  lastMs_ = nowMs;

  if (current_ < target_) {
    current_ += accel_ * dt;
    if (current_ > target_) current_ = target_;
  } else if (current_ > target_) {
    current_ -= accel_ * dt;
    if (current_ < target_) current_ = target_;
  }
  if (current_ < 0.0f) current_ = 0.0f;

  writeCurrent();
}

void RateGovernor::writeCurrent() {
  if (!pwm_) return;
  pwm_->writeDuty(spmToDuty(current_));
}

uint32_t RateGovernor::spmToDuty(float spm) const {
  if (!pwm_ || spm <= 0.0f) return 0;
  if (spm >= CAL_SPM[CAL_N - 1]) {
    return (uint32_t)(pwm_->maxDuty() * (CAL_PCT[CAL_N - 1] / 100.0f));
  }

  for (size_t i = 1; i < CAL_N; i++) {
    if (spm <= CAL_SPM[i]) {
      float t = (spm - CAL_SPM[i - 1]) / (CAL_SPM[i] - CAL_SPM[i - 1]);
      float pct = CAL_PCT[i - 1] + t * (CAL_PCT[i] - CAL_PCT[i - 1]);
      return (uint32_t)(pwm_->maxDuty() * (pct / 100.0f));
    }
  }
  return 0;
}
