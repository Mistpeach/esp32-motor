#pragma once
#include <Arduino.h>
#include <WebSocketsServer.h>
#include <functional>

class WifiLink {
 public:
  using AcceptFn = std::function<bool()>;
  using LineFn = std::function<void(const String&)>;
  using VoidFn = std::function<void()>;

  void begin(const String& ssid, const String& pass);
  void loop();

  void setEnabled(bool en);
  bool enabled() const { return enabled_; }
  bool clientConnected() const { return client_ >= 0; }

  void sendLine(const String& s);
  void setAcceptFn(AcceptFn fn) { accept_ = fn; }
  void setLineFn(LineFn fn) { line_ = fn; }
  void setDisconnectFn(VoidFn fn) { disconnect_ = fn; }

  String ip() const;
  String modeName() const;
  int rawMode() const;
  String ssid() const { return ssid_; }
  String pass() const { return pass_; }

 private:
  void startNetwork();
  void startServer();
  void stopServer();
  static void onWsEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length);

  WebSocketsServer* ws_ = nullptr;
  int8_t client_ = -1;
  bool enabled_ = false;
  String ssid_;
  String pass_;
  uint32_t bootMs_ = 0;
  uint32_t lastRetryMs_ = 0;

  AcceptFn accept_;
  LineFn line_;
  VoidFn disconnect_;
};
