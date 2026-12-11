#pragma once
#include <stdint.h>

enum class Source : uint8_t {
  NONE = 0,
  BLE  = 1,
  WIFI = 2,
  USB  = 3
};

enum class AdvMode : uint8_t {
  AUTO    = 0,
  CUSTOM  = 1,
  LOVENSE = 2
};
