#pragma once
#include <Arduino.h>

// ---------------- Hardware ----------------
#define PIN_PWM             4
#define PWM_FREQ            20000
// ESP32-C3 + Arduino 2.x: 20 kHz / 11-bit is rejected by LEDC
// (clock divider limit). 10-bit works and is what the firmware uses.
#define PWM_RES_HI          10
#define PWM_RES_LO          9

// ---------------- Identity ----------------
#define FW_VERSION          "1.0.0"
#define DEVICE_PREFIX       "TC-Rate"
#define LOVENSE_NAME        "LVS-Lush3"

// Custom GATT service (web host)
#define CUSTOM_SERVICE_UUID "5f1b0001-7a3c-4d2e-9b6f-1a2b3c4d5e6f"
#define CUSTOM_RX_UUID      "5f1b0002-7a3c-4d2e-9b6f-1a2b3c4d5e6f"
#define CUSTOM_TX_UUID      "5f1b0003-7a3c-4d2e-9b6f-1a2b3c4d5e6f"
#define CUSTOM_CAPS_UUID    "5f1b0004-7a3c-4d2e-9b6f-1a2b3c4d5e6f"

// Lovense first-generation service (Buttplug/Intiface, xToys)
#define LOVENSE_SERVICE_UUID "0000fff0-0000-1000-8000-00805f9b34fb"
#define LOVENSE_RX_UUID      "0000fff1-0000-1000-8000-00805f9b34fb" // notify (device -> host)
#define LOVENSE_TX_UUID      "0000fff2-0000-1000-8000-00805f9b34fb" // write  (host -> device)

// ---------------- Motion defaults ----------------
// Measured: 24 V, loaded, 3 full out-and-back cycles per second = 180 SPM.
#define DEFAULT_MAX_SPM     180.0f
#define DEFAULT_MIN_SPM     10.0f
#define DEFAULT_MAX_SAFE    0.80f
#define DEFAULT_DEAD_ZONE   0.10f
#define DEFAULT_RAMP_MS     400
#define DEFAULT_TIMEOUT_MS  2000
#define USB_IDLE_RELEASE_MS 3000
#define ADV_SWITCH_MS       3000
#define MAX_RUN_MS          (30UL * 60UL * 1000UL)
#define COOLDOWN_MS         (5UL * 60UL * 1000UL)

// ---------------- WiFi ----------------
// WiFi credentials are provisioned from the web UI and stored in NVS.
// The device never starts an AP; no credentials means WiFi stays off.
#define WS_PORT             81
#define WIFI_STA_RETRY_MS   10000

// ---------------- Debug ----------------
// Keep protocol on USB CDC (Serial). Debug on UART0 (Serial0).
#define DBG_BEGIN()         do { Serial0.begin(115200); } while (0)
#define DBG(...)            do { Serial0.printf(__VA_ARGS__); } while (0)
