/*
 * 555 电机 BLE 测试固件
 * 芯片：ESP32-C3
 * 驱动：IBT-2（BTS7960 双半桥）
 *
 * 接线：
 *   ESP32-C3 3V3  -> IBT-2 VCC / R_EN / L_EN
 *   ESP32-C3 GND  -> IBT-2 GND / 24V 电源负极
 *   ESP32-C3 GPIO4-> IBT-2 RPWM
 *   IBT-2 LPWM    -> GND
 *   IBT-2 R_IS/L_IS 悬空
 *   IBT-2 B+      -> 24V+
 *   IBT-2 B-      -> 24V-
 *   IBT-2 M+      -> PPTC -> 电机+
 *   IBT-2 M-      -> 电机-
 *
 * BLE 协议：
 *   Service       0000ffe0-0000-1000-8000-00805f9b34fb
 *   Characteristic0000ffe1-0000-1000-8000-00805f9b34fb
 *   写入 1 字节：0-100（百分比）
 *   读取/通知 1 字节：当前实际百分比
 *
 * Arduino-ESP32 核心 2.x / 3.x 都兼容（LEDC API 自动切换）。
 */

#include <Arduino.h>
#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#endif

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <string>

// -------------------- 可调参数 --------------------
#define PIN_PWM             4
#define PWM_FREQ            20000     // 20 kHz，避开人耳
#define PWM_RES             10        // 10 bit -> 0..1023
#define PWM_MAX             ((1 << PWM_RES) - 1)

#define RAMP_STEP           1         // 每 10 ms 变化 1%
#define RAMP_INTERVAL_MS    10        // 100 Hz 斜坡
#define DEADZONE_PERCENT    2         // 0..2% 视为停止，避免低速堵转

#define DEVICE_NAME         "555-Motor"
static const char* SERVICE_UUID = "0000ffe0-0000-1000-8000-00805f9b34fb";
static const char* CHAR_UUID    = "0000ffe1-0000-1000-8000-00805f9b34fb";

// -------------------- 全局状态 --------------------
static BLECharacteristic* pChar = nullptr;
static volatile int targetPercent = 0;   // BLE 写入的目标
static int currentPercent = 0;           // 斜坡后的实际值
static bool deviceConnected = false;
static unsigned long lastRampMs = 0;

// -------------------- PWM --------------------
static void applyDuty(int percent) {
  percent = constrain(percent, 0, 100);
  if (percent <= DEADZONE_PERCENT) percent = 0;

  uint32_t duty = (uint32_t)percent * (uint32_t)PWM_MAX / 100U;

#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcWrite(PIN_PWM, duty);
#else
  ledcWrite(0, duty);
#endif
}

static void pwmInit() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcAttach(PIN_PWM, PWM_FREQ, PWM_RES);
  ledcWrite(PIN_PWM, 0);
#else
  ledcSetup(0, PWM_FREQ, PWM_RES);
  ledcAttachPin(PIN_PWM, 0);
  ledcWrite(0, 0);
#endif
}

// -------------------- BLE 回调 --------------------
class ServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) override {
    deviceConnected = true;
    Serial.println("BLE connected");
  }

  void onDisconnect(BLEServer* pServer) override {
    deviceConnected = false;
    targetPercent = 0;                 // 断开即停机
    Serial.println("BLE disconnected -> target 0");
    BLEDevice::startAdvertising();     // 重新广播
  }
};

class CharCB : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pCharacteristic) override {
    String value = pCharacteristic->getValue();
    if (value.length() < 1) return;

    int pct = (uint8_t)value[0];
    if (pct > 100) pct = 100;

    targetPercent = pct;
    Serial.printf("RX: %d%%\n", pct);

    uint8_t out = (uint8_t)pct;
    pCharacteristic->setValue(&out, 1);
    if (deviceConnected) pCharacteristic->notify();
  }

  void onRead(BLECharacteristic* pCharacteristic) override {
    uint8_t out = (uint8_t)currentPercent;
    pCharacteristic->setValue(&out, 1);
  }
};

// -------------------- setup / loop --------------------
void setup() {
  Serial.begin(115200);
  delay(300);

  pwmInit();                           // 上电 PWM=0
  Serial.println("PWM init done, GPIO4 = 0%");

  BLEDevice::init(DEVICE_NAME);
  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new ServerCB());

  BLEService* service = server->createService(SERVICE_UUID);
  pChar = service->createCharacteristic(
      CHAR_UUID,
      BLECharacteristic::PROPERTY_READ |
      BLECharacteristic::PROPERTY_WRITE |
      BLECharacteristic::PROPERTY_WRITE_NR |
      BLECharacteristic::PROPERTY_NOTIFY);
  pChar->setCallbacks(new CharCB());

  uint8_t zero = 0;
  pChar->setValue(&zero, 1);
  service->start();

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->setScanResponse(true);
  adv->setMinPreferred(0x06);
  adv->start();

  Serial.println("Advertising as 555-Motor");
}

void loop() {
  unsigned long now = millis();
  if (now - lastRampMs >= RAMP_INTERVAL_MS) {
    lastRampMs = now;

    int t = targetPercent;
    if (currentPercent < t) {
      currentPercent += RAMP_STEP;
      if (currentPercent > t) currentPercent = t;
    } else if (currentPercent > t) {
      currentPercent -= RAMP_STEP;
      if (currentPercent < t) currentPercent = t;
    }
    applyDuty(currentPercent);
  }
  delay(1);
}

