#pragma once
#include <Arduino.h>
#include <Preferences.h>

class Storage {
 public:
  void begin();
  String wifiSsid();
  String wifiPass();
  bool hasWifi();
  void saveWifi(const String& ssid, const String& pass);

  float maxSpm();
  void saveMaxSpm(float v);
  uint16_t maxSafePermille();
  void saveMaxSafePermille(uint16_t v);
  uint16_t deadPermille();
  void saveDeadPermille(uint16_t v);

  uint8_t advMode();
  void saveAdvMode(uint8_t mode);

 private:
  Preferences prefs;
};
