#include "wifi_link.h"
#include "config.h"
#include <WiFi.h>
#include <ESPmDNS.h>

namespace {
WifiLink* g_wifi = nullptr;
}

void WifiLink::begin(const String& ssid, const String& pass) {
  g_wifi = this;
  ssid_ = ssid;
  pass_ = pass;
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  // ESP-IDF requires WiFi modem sleep when WiFi and BLE coexist. Disabling it
  // triggers "Should enable WiFi modem sleep when both WiFi and Bluetooth are
  // enabled" and aborts.
  WiFi.setSleep(true);

  bootMs_ = millis();
  lastRetryMs_ = millis();
  if (ssid_.length()) {
    startNetwork();
    startServer();
  }

  if (!ssid_.length()) {
    DBG("WiFi not provisioned\n");
  } else if (!MDNS.begin("tcrate")) {
    DBG("mDNS start failed\n");
  } else {
    MDNS.addService("http", "tcp", WS_PORT);
  }
  enabled_ = true;
}

void WifiLink::loop() {
  if (!ssid_.length()) return;
  if (ws_) ws_->loop();

  if (WiFi.status() != WL_CONNECTED &&
      (uint32_t)(millis() - lastRetryMs_) > WIFI_STA_RETRY_MS) {
    lastRetryMs_ = millis();
    WiFi.reconnect();
  }
}

void WifiLink::setEnabled(bool en) {
  if (en == enabled_) return;
  enabled_ = en;
  // Keep the STA link alive at all times. "Disabling WiFi" here only closes
  // the WebSocket server, so BLE/USB can own the motion channel without
  // tearing down the LAN association (and without the C3 WiFi shutdown crash).
  if (!en) {
    // Only stop accepting WebSocket clients. Never touch the WiFi driver
    // here: C3 can abort if WiFi is torn down while associating.
    stopServer();
  } else {
    if (!ssid_.length()) { stopServer(); return; }
    if (WiFi.status() != WL_CONNECTED) {
      lastRetryMs_ = millis();
      startNetwork();
    }
    startServer();
    if (MDNS.begin("tcrate")) {
      MDNS.addService("http", "tcp", WS_PORT);
    }
  }
}

void WifiLink::sendLine(const String& s) {
  if (ws_ && client_ >= 0) {
    String tmp = s;
    tmp += "\n";
    ws_->sendTXT((uint8_t)client_, tmp);
  }
}

String WifiLink::ip() const {
  if (WiFi.status() == WL_CONNECTED) {
    return WiFi.localIP().toString();
  }
  return String("0.0.0.0");
}

String WifiLink::modeName() const {
  if (WiFi.status() == WL_CONNECTED) return String("STA");
  return String("STA?");
}

int WifiLink::rawMode() const {
  return (int)WiFi.getMode();
}

void WifiLink::startNetwork() {
  if (!ssid_.length()) return;
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(true);
  WiFi.begin(ssid_.c_str(), pass_.c_str());
  DBG("WiFi STA begin ssid=%s\n", ssid_.c_str());
}

void WifiLink::startServer() {
  if (!ssid_.length() || ws_) return;
  ws_ = new WebSocketsServer(WS_PORT);
  ws_->begin();
  ws_->onEvent(WifiLink::onWsEvent);
  ws_->enableHeartbeat(15000, 3000, 2);
  DBG("WS server on %d\n", WS_PORT);
}

void WifiLink::stopServer() {
  if (ws_) {
    ws_->close();
    delete ws_;
    ws_ = nullptr;
  }
  client_ = -1;
}

void WifiLink::onWsEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
  WifiLink* self = g_wifi;
  if (!self) return;

  switch (type) {
    case WStype_CONNECTED: {
      if (self->client_ >= 0) {
        if (self->ws_) {
          self->ws_->sendTXT(num, "BUSY");
          self->ws_->disconnect(num);
        }
        return;
      }
      if (!self->accept_ || !self->accept_()) {
        if (self->ws_) {
          self->ws_->sendTXT(num, "BUSY");
          self->ws_->disconnect(num);
        }
        return;
      }
      self->client_ = (int8_t)num;
      DBG("WS client %u connected\n", num);
      break;
    }
    case WStype_DISCONNECTED: {
      if (self->client_ == (int8_t)num) {
        self->client_ = -1;
        if (self->disconnect_) self->disconnect_();
      }
      break;
    }
    case WStype_TEXT: {
      if (self->client_ != (int8_t)num) return;
      if (!self->line_) return;
      String s;
      s.reserve(length);
      for (size_t i = 0; i < length; i++) s += (char)payload[i];
      s.trim();
      if (s.length()) self->line_(s);
      break;
    }
    default:
      break;
  }
}
