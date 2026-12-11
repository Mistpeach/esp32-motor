#include <Arduino.h>
#include <esp_task_wdt.h>

#include "config.h"
#include "types.h"
#include "pwm_out.h"
#include "rate_governor.h"
#include "storage.h"
#include "transport_arbiter.h"
#include "ble_link.h"
#include "wifi_link.h"
#include "usb_link.h"
#include "protocol.h"

namespace {

PwmOut g_pwm;
RateGovernor g_gov;
Storage g_storage;
TransportArbiter g_arb;
BleLink g_ble;
WifiLink g_wifi;
UsbLink g_usb;

uint32_t g_lastCommandMs = 0;
uint32_t g_runSinceMs = 0;
uint32_t g_overheatUntilMs = 0;
bool g_overheatLatch = false;
bool g_lastWasLovense = false;
uint32_t g_rebootAtMs = 0;

int b64val(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

String b64decode(const String& in) {
  String out;
  uint32_t acc = 0;
  int bits = 0;
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c == '=') break;
    int v = b64val(c);
    if (v < 0) continue;
    acc = (acc << 6) | (uint32_t)v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out += (char)((acc >> bits) & 0xFF);
    }
  }
  return out;
}

void applyStoredConfig() {
  g_gov.setConfig(g_storage.maxSpm(), g_storage.maxSafePermille() / 1000.0f,
                  g_storage.deadPermille() / 1000.0f);
}

String caps() {
  return capsLine(g_gov.maxSpm(), g_gov.minSpm(), DEFAULT_RAMP_MS);
}

String statusLine() {
  String s = "STATUS ";
  s += String((int)g_arb.active());
  s += ",";
  s += String(g_gov.currentSpm(), 1);
  s += ",";
  s += String(g_gov.targetSpm(), 1);
  s += ",";
  s += String(g_gov.maxSpm(), 0);
  s += ",";
  s += String(g_gov.minSpm(), 0);
  s += ",";
  s += g_gov.estopLatched() ? "1" : "0";
  s += ",";
  s += g_wifi.ip();
  s += ",";
  s += g_wifi.modeName();
  s += ",pwm";
  s += String(g_pwm.resolution());
  s += ",wmode";
  s += String(g_wifi.rawMode());
  return s;
}

void sendTo(Source src, const String& line) {
  switch (src) {
    case Source::BLE:
      g_ble.notifyCustom(line);
      break;
    case Source::WIFI:
      g_wifi.sendLine(line);
      break;
    case Source::USB:
      g_usb.sendLine(line);
      break;
    default:
      break;
  }
}

void applyTransport(Source s) {
  DBG("transport -> %d\n", (int)s);
  g_ble.setEnabled(s == Source::NONE || s == Source::BLE);
  g_wifi.setEnabled(s == Source::NONE || s == Source::WIFI);
  g_usb.setAccepting(s == Source::NONE || s == Source::USB);
}

bool startsWithCI(const String& s, const char* prefix) {
  size_t n = strlen(prefix);
  if (s.length() < n) return false;
  for (size_t i = 0; i < n; i++) {
    if (tolower(s[i]) != tolower(prefix[i])) return false;
  }
  return true;
}

void handleLovense(const String& raw) {
  String s = raw;
  s.trim();
  if (s.length() == 0) return;

  g_lastWasLovense = true;
  auto reply = [](const String& r) { g_ble.notifyLovense(r); };

  if (startsWithCI(s, "Vibrate:") || startsWithCI(s, "Vibrate2:")) {
    int idx = s.indexOf(':');
    int n = s.substring(idx + 1).toInt();
    if (n < 0) n = 0;
    if (n > 20) n = 20;
    if (n == 0) {
      g_gov.stop(300);
    } else if (g_overheatLatch) {
      reply("ERR;");
      return;
    } else {
      g_gov.setTargetIntensity(n / 20.0f, 300);
    }
    reply("OK;");
    return;
  }

  if (startsWithCI(s, "Mply:")) {
    int idx = s.indexOf(':');
    int n = s.substring(idx + 1).toInt();
    // -1 means "leave this feature unchanged" in Lovense Mply.
    if (n < 0) {
      reply("OK;");
      return;
    }
    if (n > 20) n = 20;
    if (n == 0) {
      g_gov.stop(300);
    } else if (g_overheatLatch) {
      reply("ERR;");
      return;
    } else {
      g_gov.setTargetIntensity(n / 20.0f, 300);
    }
    reply("OK;");
    return;
  }

  if (startsWithCI(s, "DeviceType")) {
    reply(String("S:10:") + g_ble.deviceId() + ";");
    return;
  }

  if (startsWithCI(s, "Battery")) {
    reply("100;");
    return;
  }

  if (startsWithCI(s, "Status")) {
    reply("2;");
    return;
  }

  if (startsWithCI(s, "PowerOff")) {
    g_gov.stop(300);
    reply("OK;");
    return;
  }

  // Setting queries used by some hosts: answer benignly.
  if (startsWithCI(s, "GetAS") || startsWithCI(s, "GetLight") ||
      startsWithCI(s, "GetAlight") || startsWithCI(s, "GetBatch") ||
      startsWithCI(s, "GetLevel") || startsWithCI(s, "GetPatten")) {
    reply("OK;");
    return;
  }

  reply("ERR;");
}

void handleCustom(Source src, const String& line) {
  CustomCommand cmd;
  if (!parseCustom(line, cmd)) {
    sendTo(src, "ERR 1");
    return;
  }

  g_lastWasLovense = false;
  g_lastCommandMs = millis();

  switch (cmd.type) {
    case 'R': {
      if (g_gov.estopLatched()) {
        sendTo(src, "ERR 5");
        return;
      }
      if (g_overheatLatch) {
        sendTo(src, "ERR 4");
        return;
      }
      long req = cmd.a;
      if (req < 0) req = 0;
      float safeLimit = g_gov.maxSpm() * g_gov.maxSafe();
      if (req > (long)safeLimit) {
        req = (long)safeLimit;
        sendTo(src, String("LIM ") + String(req));
      }
      uint32_t ramp = cmd.hasB ? (uint32_t)cmd.b : DEFAULT_RAMP_MS;
      if (ramp > 5000) ramp = 5000;
      g_gov.setTargetSpm((float)req, ramp);
      // No per-command OK: rate commands arrive at 20 Hz and would flood BLE.
      break;
    }
    case 'N': {
      if (g_gov.estopLatched()) { sendTo(src, "ERR 5"); return; }
      if (g_overheatLatch) { sendTo(src, "ERR 4"); return; }
      long n = cmd.a;
      if (n < 0) n = 0;
      if (n > 1000) n = 1000;
      g_gov.setTargetIntensity(n / 1000.0f, DEFAULT_RAMP_MS);
      break;
    }
    case 'A': {
      g_storage.saveMaxSpm((float)cmd.a);
      applyStoredConfig();
      sendTo(src, "OK");
      break;
    }
    case 'D': {
      uint16_t v = cmd.a < 50 ? 50 : (cmd.a > 1000 ? 1000 : (uint16_t)cmd.a);
      g_storage.saveMaxSafePermille(v);
      applyStoredConfig();
      sendTo(src, "OK");
      break;
    }
    case 'Z': {
      uint16_t v = cmd.a < 0 ? 0 : (cmd.a > 999 ? 999 : (uint16_t)cmd.a);
      g_storage.saveDeadPermille(v);
      applyStoredConfig();
      sendTo(src, "OK");
      break;
    }
    case 'W': {
      if (cmd.arg.length()) g_storage.saveWifi(b64decode(cmd.arg), g_storage.wifiPass());
      sendTo(src, "OK");
      break;
    }
    case 'U': {
      if (cmd.arg.length()) g_storage.saveWifi(g_storage.wifiSsid(), b64decode(cmd.arg));
      sendTo(src, "OK");
      break;
    }
    case 'K': {
      applyStoredConfig();
      bool wifiChanged = (g_storage.wifiSsid() != g_wifi.ssid()) ||
                         (g_storage.wifiPass() != g_wifi.pass());
      sendTo(src, String("OK CFG,reboot=") + (wifiChanged ? "1" : "0"));
      if (wifiChanged) {
        g_rebootAtMs = millis() + 1200;
        DBG("config saved, reboot scheduled\n");
      }
      break;
    }
    case 'S':
      g_gov.stop(400);
      sendTo(src, "OK");
      break;
    case 'H':
      g_gov.halt();
      sendTo(src, "OK");
      break;
    case 'P':
      sendTo(src, String("PONG ") + String(millis()));
      break;
    case 'C':
      if (src == Source::BLE) {
        sendTo(src, capsShortLine(g_gov.maxSpm(), g_gov.minSpm(), DEFAULT_RAMP_MS));
      } else {
        sendTo(src, caps());
      }
      break;
    case 'I':
      sendTo(src, infoLine(g_wifi.ip(), g_ble.deviceId()) + " pwm=" + String(g_pwm.resolution()));
      break;
    case 'E':
      g_gov.estop();
      g_overheatLatch = false;
      sendTo(src, "OK");
      break;
    case 'X':
      g_gov.clearEstop();
      g_overheatLatch = false;
      g_overheatUntilMs = 0;
      sendTo(src, "OK");
      break;
    case 'T': {
      if (g_gov.estopLatched()) {
        sendTo(src, "ERR 5");
        break;
      }
      if (g_overheatLatch) {
        sendTo(src, "ERR 4");
        break;
      }
      uint32_t seconds = cmd.hasB ? (uint32_t)cmd.b : 10;
      if (seconds < 1) seconds = 1;
      if (seconds > 60) seconds = 60;
      g_gov.testDuty((int)cmd.a, seconds * 1000);
      sendTo(src, "OK " + String(seconds));
      break;
    }
    case 'M': {
      int m = cmd.arg.toInt();
      if (m < 0) m = 0;
      if (m > 2) m = 2;
      g_storage.saveAdvMode((uint8_t)m);
      g_ble.setAdvMode((uint8_t)m);
      sendTo(src, "OK");
      break;
    }
    case '?':
      sendTo(src, statusLine());
      break;
    default:
      sendTo(src, "ERR 1");
      break;
  }
}

void handleBleEvents() {
  if (g_ble.takeConnectEvent()) {
    if (!g_arb.request(Source::BLE)) {
      g_ble.disconnectCentral();
    } else {
      g_lastCommandMs = millis();
      g_lastWasLovense = false;
    }
  }

  if (g_ble.takeDisconnectEvent()) {
    if (g_arb.active() == Source::BLE) {
      g_gov.stop(300);
    }
    g_lastWasLovense = false;
    g_arb.release(Source::BLE);
  }

  std::string line;
  bool lovense = false;
  while (g_ble.popLine(line, lovense)) {
    g_lastCommandMs = millis();
    if (lovense) {
      handleLovense(String(line.c_str()));
    } else {
      handleCustom(Source::BLE, String(line.c_str()));
    }
  }
}

void safetyCheck(uint32_t now) {
  Source active = g_arb.active();

  // Lovense hosts (xToys/Intiface) do not send heartbeats: they expect the
  // vibration level to stay until changed or disconnected. Do not apply the
  // custom-protocol 2 s timeout while the last command was a Lovense command.
  bool lovenseHold = (active == Source::BLE && g_lastWasLovense);

  if (active == Source::NONE) {
    if (g_gov.currentSpm() > 0.5f) g_gov.stop(500);
  } else if (!lovenseHold &&
             (uint32_t)(now - g_lastCommandMs) > DEFAULT_TIMEOUT_MS) {
    if (g_gov.currentSpm() > 0.5f) g_gov.stop(500);
  }

  if (active == Source::USB &&
      (uint32_t)(now - g_lastCommandMs) > USB_IDLE_RELEASE_MS) {
    g_arb.release(Source::USB);
    g_gov.stop(500);
  }

  if (!g_overheatLatch && g_gov.currentSpm() > 1.0f) {
    if (g_runSinceMs == 0) {
      g_runSinceMs = now;
    } else if ((uint32_t)(now - g_runSinceMs) > MAX_RUN_MS) {
      g_gov.stop(1000);
      g_overheatLatch = true;
      g_overheatUntilMs = now + COOLDOWN_MS;
      g_runSinceMs = 0;
      DBG("overheat cooldown\n");
    }
  } else if (g_gov.currentSpm() <= 1.0f) {
    g_runSinceMs = 0;
  }

  if (g_overheatLatch) {
    if ((int32_t)(now - g_overheatUntilMs) >= 0) {
      g_overheatLatch = false;
      g_overheatUntilMs = 0;
    } else if (g_gov.currentSpm() > 0.5f) {
      g_gov.stop(1000);
    }
  }
}

}  // namespace

void setup() {
  DBG_BEGIN();
  delay(50);
  DBG("\nTC-Rate boot\n");

  g_pwm.begin();
  g_gov.begin(&g_pwm);
  g_storage.begin();
  applyStoredConfig();

  g_ble.begin(g_storage.advMode(), capsShortLine(g_gov.maxSpm(), g_gov.minSpm(), DEFAULT_RAMP_MS));
  g_wifi.begin(g_storage.wifiSsid(), g_storage.wifiPass());
  g_usb.begin();

  g_arb.onChange(applyTransport);

  g_usb.setLineFn([](const String& line) -> bool {
    if (!g_arb.request(Source::USB)) {
      g_usb.sendLine("BUSY");
      return true;
    }
    g_lastCommandMs = millis();
    handleCustom(Source::USB, line);
    return true;
  });

  g_wifi.setAcceptFn([]() -> bool {
    if (!g_arb.request(Source::WIFI)) return false;
    g_lastCommandMs = millis();
    return true;
  });
  g_wifi.setLineFn([](const String& line) {
    g_lastCommandMs = millis();
    handleCustom(Source::WIFI, line);
  });
  g_wifi.setDisconnectFn([]() {
    if (g_arb.active() == Source::WIFI) g_gov.stop(300);
    g_arb.release(Source::WIFI);
  });

  applyTransport(Source::NONE);

  esp_task_wdt_init(5, true);
  esp_task_wdt_add(NULL);

  DBG("ready name=%s id=%s\n", g_ble.currentName().c_str(), g_ble.deviceId().c_str());
}

void loop() {
  esp_task_wdt_reset();

  g_usb.loop();
  g_wifi.loop();
  g_ble.loop();

  handleBleEvents();

  uint32_t now = millis();
  if (g_rebootAtMs && (int32_t)(now - g_rebootAtMs) >= 0) {
    g_gov.halt();
    DBG("rebooting for new WiFi config\n");
    delay(100);
    ESP.restart();
  }
  g_gov.update(now);
  safetyCheck(now);

  delay(1);
}
