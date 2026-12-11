#include "storage.h"
#include "config.h"

void Storage::begin() {
  prefs.begin("tcrate", false);
}

String Storage::wifiSsid() {
  return prefs.getString("ssid", "");
}

String Storage::wifiPass() {
  return prefs.getString("pass", "");
}

bool Storage::hasWifi() {
  return wifiSsid().length() > 0;
}

void Storage::saveWifi(const String& ssid, const String& pass) {
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
}

float Storage::maxSpm() {
  float v = prefs.getFloat("maxspm", DEFAULT_MAX_SPM);
  if (v < 10.0f) v = 10.0f;
  if (v > 300.0f) v = 300.0f;
  return v;
}

void Storage::saveMaxSpm(float v) {
  if (v < 10.0f) v = 10.0f;
  if (v > 300.0f) v = 300.0f;
  prefs.putFloat("maxspm", v);
}

uint16_t Storage::maxSafePermille() {
  uint16_t v = prefs.getUShort("maxsafe", (uint16_t)(DEFAULT_MAX_SAFE * 1000));
  if (v < 50) v = 50;
  if (v > 1000) v = 1000;
  return v;
}

void Storage::saveMaxSafePermille(uint16_t v) {
  if (v < 50) v = 50;
  if (v > 1000) v = 1000;
  prefs.putUShort("maxsafe", v);
}

uint16_t Storage::deadPermille() {
  uint16_t v = prefs.getUShort("dead", (uint16_t)(DEFAULT_DEAD_ZONE * 1000));
  uint16_t maxSafe = maxSafePermille();
  if (v >= maxSafe) v = maxSafe > 0 ? maxSafe - 1 : 0;
  return v;
}

void Storage::saveDeadPermille(uint16_t v) {
  uint16_t maxSafe = maxSafePermille();
  if (v >= maxSafe) v = maxSafe > 0 ? maxSafe - 1 : 0;
  prefs.putUShort("dead", v);
}

uint8_t Storage::advMode() {
  return prefs.getUChar("adv", 0);
}

void Storage::saveAdvMode(uint8_t mode) {
  prefs.putUChar("adv", mode);
}
