/*
 * BedJet BLE Client
 *
 * ESP32 acts as BLE central — scans for a BedJet V3 peripheral, connects,
 * subscribes to status notifications, and writes commands.
 *
 * One connection at a time: connecting via ESP32 drops the phone app.
 */

#ifndef BEDJET_BLE_H
#define BEDJET_BLE_H

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEClient.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include "config.h"

struct BedJetStatus {
  uint8_t  mode;          // BEDJET_MODE_* constants
  uint8_t  fan_step;      // 0–19
  uint8_t  temp_wire;     // Encoded — use BedJetBLE::decodeTemp()
  uint8_t  actual_wire;   // Outlet temp (encoded)
  uint8_t  ambient_wire;  // Ambient temp (encoded)
  uint8_t  hours_left;
  uint8_t  minutes_left;
  uint8_t  seconds_left;
  bool     beeps_muted;
  bool     valid;         // False until first notification received
};

class BedJetBLE {
public:
  BedJetBLE();

  void init();
  void startScan();
  void tick();           // Call from loop()

  bool isConnected() const;
  bool hasFoundDevice() const;
  const BedJetStatus& getStatus() const;

  // Commands — return false if not connected
  bool sendOff();
  bool sendCool();
  bool sendHeat();
  bool sendTurbo();
  bool sendDry();
  bool sendExtendedHeat();
  bool sendPreset(uint8_t preset_btn);  // BEDJET_BTN_M1/M2/M3
  bool sendFanStep(uint8_t step);       // 0–19
  bool sendTempF(uint8_t fahrenheit);   // 66–104°F
  bool sendRuntime(uint8_t hours, uint8_t minutes);
  bool syncClock(uint8_t hour, uint8_t minute);
  bool requestStatus();

  // Temperature encoding helpers
  static uint8_t encodeTempF(uint8_t fahrenheit);
  static uint8_t decodeTempF(uint8_t wire_byte);

private:
  BLEClient*          _client;
  BLERemoteService*   _service;
  BLERemoteCharacteristic* _statusChar;
  BLERemoteCharacteristic* _cmdChar;

  BedJetStatus _status;
  bool _connected;
  bool _foundDevice;
  bool _connectPending;
  BLEAddress _targetAddress;
  std::string _targetName;

  bool _writeCmd(const uint8_t* data, size_t len);
  bool _subscribeStatus();
  bool _connect();
  void _disconnect();

  // Notification callback — static trampoline → instance method
  static void _onNotify(BLERemoteCharacteristic* ch, uint8_t* data, size_t len, bool notify);
  void _handleStatus(uint8_t* data, size_t len);

  friend class BedJetScanCallbacks;
  friend class BedJetClientCallbacks;
};

// Global instance pointer for BLE callbacks (ESP32 Bluedroid pattern)
extern BedJetBLE* g_bedjetBLE;

#endif // BEDJET_BLE_H
