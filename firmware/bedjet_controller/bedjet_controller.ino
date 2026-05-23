/*
 * BedJet Hub Firmware
 *
 * ESP32-S3 Mini — BLE central for BedJet V3 + WiFi/MQTT bridge for Home Assistant
 *
 * Architecture:
 * - config.h:        All constants, pins, BedJet protocol and MQTT topic definitions
 * - bedjet_ble:      BLE central — scans, connects, commands BedJet V3
 * - hub_ble:         BLE peripheral — GATT server fallback for direct phone control
 * - wifi_manager:    WiFi connection + NVS credential storage
 * - mqtt_manager:    PubSubClient wrapper — publish status, subscribe to commands
 * - power_manager:   Onboard WS2812 LED status indicator
 *
 * Primary control path (normal operation):
 *   Google Home → Home Assistant → MQTT → [this ESP32] → BLE → BedJet V3
 *
 * Fallback control path (no WiFi / direct):
 *   Phone → BLE (hub_ble GATT server) → [this ESP32] → BLE → BedJet V3
 *
 * WiFi credentials: provision once via Serial — send "WIFI:ssid:password\n"
 */

#include <Arduino.h>
#include "config.h"
#include "bedjet_ble.h"
#include "hub_ble.h"
#include "wifi_manager.h"
#include "mqtt_manager.h"
#include "power_manager.h"

BedJetBLE   bedjet;
HubBLE      hub;
WiFiManager wifi;
MQTTManager mqtt;
PowerManager power;

DeviceState state = STATE_SCANNING;

static unsigned long _lastStatusPush  = 0;
static unsigned long _lastScanAttempt = 0;
static bool _bedjetWasConnected = false;

// ===== Serial provisioning =====
// Send "WIFI:yourssid:yourpassword\n" over USB serial to provision WiFi.
static void checkSerialProvisioning() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();

  if (line.startsWith("WIFI:")) {
    int firstColon = line.indexOf(':', 5);
    if (firstColon < 0) {
      Serial.println("[PROV] Bad format. Use: WIFI:ssid:password");
      return;
    }
    String ssid = line.substring(5, firstColon);
    String pass = line.substring(firstColon + 1);
    wifi.saveCredentials(ssid.c_str(), pass.c_str());
    Serial.printf("[PROV] Saved WiFi: '%s' — reboot to connect\n", ssid.c_str());
  }
}

// ===== Setup =====

void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println("\n========================================");
  Serial.printf("  BedJet Hub - v%s\n", FIRMWARE_VERSION);
  Serial.println("========================================\n");
  Serial.println("  Send 'WIFI:ssid:password' to provision WiFi");
  Serial.println();

  power.init();

  // BLE init — must come before WiFi (BLE and WiFi share radio on ESP32-S3,
  // but Bluedroid + WiFi coexistence is supported by the ESP-IDF stack)
  bedjet.init();
  hub.init();

  wifi.init();
  if (wifi.hasCredentials()) {
    wifi.connect();
  } else {
    Serial.println("[WiFi] No credentials — operating BLE-only until provisioned");
  }

  mqtt.init(MQTT_BROKER, MQTT_PORT);

  bedjet.startScan();
}

// ===== Loop =====

void loop() {
  checkSerialProvisioning();

  // WiFi + MQTT
  wifi.tick();
  if (wifi.isConnected()) {
    mqtt.tick(bedjet);
  }

  // BLE client — resolve pending connects from scan callbacks
  bedjet.tick();

  // ===== BedJet state machine =====
  if (state == STATE_SCANNING || state == STATE_ERROR) {
    if (bedjet.hasFoundDevice()) {
      state = STATE_CONNECTING;
    } else if (millis() - _lastScanAttempt >= BLE_RECONNECT_DELAY_MS) {
      _lastScanAttempt = millis();
      Serial.println("[MAIN] Scan complete, no BedJet found — retrying...");
      bedjet.startScan();
    }
  }

  if (state == STATE_CONNECTING && bedjet.isConnected()) {
    state = STATE_CONNECTED;
    Serial.println("[MAIN] BedJet connected — hub ready");
    mqtt.publishAvailability(true);
    _bedjetWasConnected = true;
  }

  if (state == STATE_CONNECTED && !bedjet.isConnected()) {
    state = STATE_SCANNING;
    _lastScanAttempt = millis();
    mqtt.publishAvailability(false);
    Serial.println("[MAIN] BedJet disconnected — rescanning...");
    delay(BLE_RECONNECT_DELAY_MS);
    bedjet.startScan();
  }

  // ===== Dispatch direct BLE hub commands → BedJet (fallback path) =====
  if (state == STATE_CONNECTED && hub.hasPendingCommand()) {
    uint8_t cmd         = hub.getPendingCmd();
    const uint8_t* args = hub.getPendingPayload();
    uint8_t argsLen     = hub.getPendingPayloadLen();

    switch (cmd) {
      case HUB_CMD_OFF:         bedjet.sendOff();          break;
      case HUB_CMD_COOL:        bedjet.sendCool();         break;
      case HUB_CMD_HEAT:        bedjet.sendHeat();         break;
      case HUB_CMD_TURBO:       bedjet.sendTurbo();        break;
      case HUB_CMD_DRY:         bedjet.sendDry();          break;
      case HUB_CMD_EXTHT:       bedjet.sendExtendedHeat(); break;
      case HUB_CMD_PRESET:
        if (argsLen >= 1) {
          uint8_t btn = BEDJET_BTN_M1 + (args[0] - 1);
          bedjet.sendPreset(btn);
        }
        break;
      case HUB_CMD_SET_TEMP_F:
        if (argsLen >= 1) bedjet.sendTempF(args[0]);
        break;
      case HUB_CMD_SET_FAN_PCT:
        if (argsLen >= 1) {
          uint8_t step = (constrain(args[0], 5, 100) / 5) - 1;
          bedjet.sendFanStep(step);
        }
        break;
      case HUB_CMD_SET_RUNTIME:
        if (argsLen >= 2) bedjet.sendRuntime(args[0], args[1]);
        break;
      case HUB_CMD_GET_STATUS:
        bedjet.requestStatus();
        break;
    }

    hub.clearPendingCommand();
  }

  // ===== Periodic status push (MQTT + hub BLE) =====
  if (millis() - _lastStatusPush >= STATUS_POLL_INTERVAL_MS) {
    _lastStatusPush = millis();

    if (state == STATE_CONNECTED) bedjet.requestStatus();

    const BedJetStatus& s = bedjet.getStatus();
    hub.sendStatus(s);
    if (wifi.isConnected()) mqtt.publishStatus(s);
  }

  // ===== LED =====
  power.updateLED(state, bedjet.isConnected());
}
