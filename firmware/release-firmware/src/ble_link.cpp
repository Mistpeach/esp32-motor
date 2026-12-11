#include "ble_link.h"
#include "config.h"

// ---------------- callbacks ----------------

class BleServerCallbacks : public NimBLEServerCallbacks {
 public:
  explicit BleServerCallbacks(BleLink* owner) : owner_(owner) {}

  void onConnect(NimBLEServer* server) override {
    (void)server;
    owner_->handleConnect();
  }

  void onDisconnect(NimBLEServer* server) override {
    (void)server;
    owner_->handleDisconnect();
  }

 private:
  BleLink* owner_;
};

class BleCustomRxCallbacks : public NimBLECharacteristicCallbacks {
 public:
  explicit BleCustomRxCallbacks(BleLink* owner) : owner_(owner) {}

  void onWrite(NimBLECharacteristic* c) override {
    owner_->handleCustomWrite(c);
  }

 private:
  BleLink* owner_;
};

class BleLovenseTxCallbacks : public NimBLECharacteristicCallbacks {
 public:
  explicit BleLovenseTxCallbacks(BleLink* owner) : owner_(owner) {}

  void onWrite(NimBLECharacteristic* c) override {
    owner_->handleLovenseWrite(c);
  }

 private:
  BleLink* owner_;
};

// ---------------- public ----------------

void BleLink::begin(uint8_t advMode, const String& caps) {
  advMode_ = advMode;
  caps_ = caps;
  buildIdentity();

  NimBLEDevice::init(std::string(customName_.c_str()));
  NimBLEDevice::setMTU(64);
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);

  server_ = NimBLEDevice::createServer();
  server_->setCallbacks(new BleServerCallbacks(this));
  server_->advertiseOnDisconnect(false);

  // Custom service for the web host.
  NimBLEService* custom = server_->createService(CUSTOM_SERVICE_UUID);
  customRx_ = custom->createCharacteristic(
      CUSTOM_RX_UUID,
      NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  customRx_->setCallbacks(new BleCustomRxCallbacks(this));
  customTx_ = custom->createCharacteristic(CUSTOM_TX_UUID, NIMBLE_PROPERTY::NOTIFY);
  customCaps_ = custom->createCharacteristic(CUSTOM_CAPS_UUID, NIMBLE_PROPERTY::READ);
  customCaps_->setValue(std::string(caps_.c_str()));
  custom->start();

  // Lovense first-generation service for xToys / Intiface.
  NimBLEService* lovense = server_->createService(LOVENSE_SERVICE_UUID);
  lovenseRx_ = lovense->createCharacteristic(
      LOVENSE_RX_UUID,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  lovenseTx_ = lovense->createCharacteristic(
      LOVENSE_TX_UUID,
      NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  lovenseTx_->setCallbacks(new BleLovenseTxCallbacks(this));
  lovense->start();

  adv_ = NimBLEDevice::getAdvertising();
  adv_->setScanResponse(true);
  adv_->setMinPreferred(0x06);
  adv_->setMaxPreferred(0x12);

  enabled_ = true;
  needAdv_ = true;
  lastSwitchMs_ = millis();
}

void BleLink::loop() {
  if (!enabled_ || connected_) {
    return;
  }
  if (needAdv_) {
    applyAdvertising();
  }
  if (advMode_ == (uint8_t)AdvMode::AUTO &&
      (uint32_t)(millis() - lastSwitchMs_) >= ADV_SWITCH_MS) {
    customPhase_ = !customPhase_;
    applyAdvertising();
  }
}

void BleLink::setEnabled(bool en) {
  if (en == enabled_) {
    return;
  }
  enabled_ = en;
  if (!en) {
    if (adv_) adv_->stop();
    needAdv_ = false;
    if (connected_) {
      disconnectCentral();
    }
  } else {
    needAdv_ = true;
    lastSwitchMs_ = millis();
  }
}

void BleLink::setAdvMode(uint8_t mode) {
  if (mode > 2) mode = 0;
  advMode_ = mode;
  if (mode == (uint8_t)AdvMode::AUTO) {
    customPhase_ = true;
  }
  if (enabled_ && !connected_) {
    needAdv_ = true;
  }
}

String BleLink::currentName() const {
  if (advMode_ == (uint8_t)AdvMode::LOVENSE) {
    return String(LOVENSE_NAME);
  }
  if (advMode_ == (uint8_t)AdvMode::CUSTOM) {
    return customName_;
  }
  return customPhase_ ? customName_ : String(LOVENSE_NAME);
}

void BleLink::setCaps(const String& caps) {
  caps_ = caps;
  if (customCaps_) {
    customCaps_->setValue(std::string(caps_.c_str()));
  }
}

void BleLink::notifyCustom(const String& msg) {
  if (!connected_ || !customTx_) return;
  std::string out(msg.c_str());
  out += "\n";
  customTx_->setValue(out);
  customTx_->notify();
}

void BleLink::notifyLovense(const String& msg) {
  if (!connected_ || !lovenseRx_) return;
  lovenseRx_->setValue(std::string(msg.c_str()));
  lovenseRx_->notify();
}

void BleLink::disconnectCentral() {
  if (!server_) return;
  std::vector<uint16_t> peers = server_->getPeerDevices();
  if (!peers.empty()) {
    server_->disconnect(peers[0]);
  }
}

bool BleLink::takeConnectEvent() {
  bool v = connectEvent_;
  connectEvent_ = false;
  return v;
}

bool BleLink::takeDisconnectEvent() {
  bool v = disconnectEvent_;
  disconnectEvent_ = false;
  return v;
}

bool BleLink::popLine(std::string& line, bool& lovense) {
  std::lock_guard<std::mutex> lock(mtx_);
  if (lines_.empty()) return false;
  line = lines_.front();
  lines_.pop_front();
  lovense = lineIsLovense_.front();
  lineIsLovense_.pop_front();
  return true;
}

// ---------------- private ----------------

void BleLink::handleConnect() {
  if (server_ && server_->getConnectedCount() > 1) {
    std::vector<uint16_t> peers = server_->getPeerDevices();
    if (!peers.empty()) server_->disconnect(peers.back());
    return;
  }
  connected_ = true;
  needAdv_ = false;
  if (adv_) adv_->stop();
  connectEvent_ = true;
}

void BleLink::handleDisconnect() {
  connected_ = false;
  lovBuf_.clear();
  customBuf_.clear();
  disconnectEvent_ = true;
  if (enabled_) {
    needAdv_ = true;
  }
}

void BleLink::handleCustomWrite(NimBLECharacteristic* c) {
  std::string v = c->getValue();
  for (char ch : v) {
    if (ch == '\n' || ch == '\r') {
      if (!customBuf_.empty()) {
        enqueue(customBuf_, false);
        customBuf_.clear();
      }
    } else if (customBuf_.size() < 200) {
      customBuf_.push_back(ch);
    } else {
      customBuf_.clear();
    }
  }
}

void BleLink::handleLovenseWrite(NimBLECharacteristic* c) {
  std::string v = c->getValue();
  for (char ch : v) {
    if (lovBuf_.size() < 256) {
      lovBuf_.push_back(ch);
    }
    size_t pos;
    while ((pos = lovBuf_.find(';')) != std::string::npos) {
      std::string cmd = lovBuf_.substr(0, pos + 1);
      lovBuf_.erase(0, pos + 1);
      enqueue(cmd, true);
    }
  }
}

void BleLink::enqueue(const std::string& line, bool lovense) {
  std::lock_guard<std::mutex> lock(mtx_);
  if (lines_.size() >= 12) {
    lines_.pop_front();
    lineIsLovense_.pop_front();
  }
  lines_.push_back(line);
  lineIsLovense_.push_back(lovense);
}

void BleLink::applyAdvertising() {
  if (!adv_ || connected_ || !enabled_) return;
  adv_->stop();
  adv_->setName(std::string(currentName().c_str()));
  adv_->start();
  needAdv_ = false;
  lastSwitchMs_ = millis();
}

void BleLink::buildIdentity() {
  uint64_t mac = ESP.getEfuseMac();
  char id[13];
  snprintf(id, sizeof(id), "%04X%04X%04X",
           (uint16_t)(mac >> 32), (uint16_t)(mac >> 16), (uint16_t)mac);
  deviceId_ = String(id);

  char suffix[5];
  snprintf(suffix, sizeof(suffix), "%04X", (uint16_t)mac);
  customName_ = String(DEVICE_PREFIX) + "-" + String(suffix);
}
