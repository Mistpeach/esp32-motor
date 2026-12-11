#include "pwm_out.h"
#include "config.h"

bool PwmOut::begin() {
  ok_ = false;
  resolution_ = PWM_RES_HI;
  maxDuty_ = (1UL << resolution_) - 1UL;

#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  if (!ledcAttach(PIN_PWM, PWM_FREQ, PWM_RES_HI)) {
    resolution_ = PWM_RES_LO;
    maxDuty_ = (1UL << resolution_) - 1UL;
    if (!ledcAttach(PIN_PWM, PWM_FREQ, PWM_RES_LO)) {
      resolution_ = 10;
      maxDuty_ = (1UL << resolution_) - 1UL;
      return false;
    }
  }
  ledcWrite(PIN_PWM, 0);
#else
  uint32_t actual = ledcSetup(0, PWM_FREQ, PWM_RES_HI);
  if (actual == 0) {
    resolution_ = PWM_RES_LO;
    maxDuty_ = (1UL << resolution_) - 1UL;
    actual = ledcSetup(0, PWM_FREQ, PWM_RES_LO);
  }
  if (actual == 0) {
    resolution_ = 10;
    maxDuty_ = (1UL << resolution_) - 1UL;
    actual = ledcSetup(0, PWM_FREQ, 10);
  }
  if (actual == 0) {
    return false;
  }
  ledcAttachPin(PIN_PWM, 0);
  ledcWrite(0, 0);
#endif

  ok_ = true;
  return true;
}

void PwmOut::writeDuty(uint32_t duty) {
  if (!ok_) {
    return;
  }
  if (duty > maxDuty_) {
    duty = maxDuty_;
  }
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcWrite(PIN_PWM, duty);
#else
  ledcWrite(0, duty);
#endif
}
