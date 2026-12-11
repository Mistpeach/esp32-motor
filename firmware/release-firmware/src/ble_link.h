#pragma once
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <deque>
#include <mutex>
#include <string>
#include "types.h"

class BleLink {
 public:
  void begin(uint8_t advMode, const String& caps);
  void loop();

  void setEnabled(bool en);
  bool enabled() const { return enabled_; }
  bool connected() const { return connected_; }

  void setAdvMode(uint8_t mode);
  uint8_t advMode() const { return advMode_; }
  String currentName() const;
  String deviceId() const { return deviceId_; }

  void setCaps(const String& caps);
  void notifyCustom(const String& msg);
  void notifyLovense(const String& msg);
  void disconnectCentral();

  bool takeConnectEvent();
  bool takeDisconnectEvent();
  bool popLine(std::string& line, bool& lovense);

 private:
  friend class BleServerCallbacks;
  friend class BleCustomRxCallbacks;
  friend class BleLovenseTxCallbacks;

  void handleConnect();
  void handleDisconnect();
  void handleCustomWrite(NimBLECharacteristic* c);
  void handleLovenseWrite(NimBLECharacteristic* c);
  void enqueue(const std::string& line, bool lovense);
  void applyAdvertising();
  void buildIdentity();

  NimBLEServer* server_ = nullptr;
  NimBLEAdvertising* adv_ = nullptr;
  NimBLECharacteristic* customRx_ = nullptr;
  NimBLECharacteristic* customTx_ = nullptr;
  NimBLECharacteristic* customCaps_ = nullptr;
  NimBLECharacteristic* lovenseRx_ = nullptr;
  NimBLECharacteristic* lovenseTx_ = nullptr;

  bool enabled_ = false;
  bool connected_ = false;
  bool needAdv_ = false;
  bool customPhase_ = true;
  uint8_t advMode_ = 0;
  uint32_t lastSwitchMs_ = 0;

  volatile bool connectEvent_ = false;
  volatile bool disconnectEvent_ = false;

  String customName_;
  String deviceId_;
  String caps_;
  std::string lovBuf_;
  std::string customBuf_;

  std::deque<std::string> lines_;
  std::deque<bool> lineIsLovense_;
  std::mutex mtx_;
};
