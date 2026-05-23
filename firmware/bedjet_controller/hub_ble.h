/*
 * Hub BLE Server
 *
 * Exposes a simple GATT server so a Google Home Matter bridge, phone app,
 * or automation system can send commands to this ESP32-S3 hub.
 *
 * Command characteristic (write): command byte + optional payload
 * Status characteristic (notify + read): latest BedJet status as JSON-lite binary
 */

#ifndef HUB_BLE_H
#define HUB_BLE_H

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include "config.h"
#include "bedjet_ble.h"

// Hub command protocol (written to OUR_CMD_CHAR_UUID)
// [CMD_BYTE, optional args...]
#define HUB_CMD_OFF          0x01
#define HUB_CMD_COOL         0x02
#define HUB_CMD_HEAT         0x03
#define HUB_CMD_TURBO        0x04
#define HUB_CMD_DRY          0x05
#define HUB_CMD_EXTHT        0x06
#define HUB_CMD_PRESET       0x10  // [0x10, preset 1-3]
#define HUB_CMD_SET_TEMP_F   0x11  // [0x11, temp_f]
#define HUB_CMD_SET_FAN_PCT  0x12  // [0x12, fan_pct 5-100]
#define HUB_CMD_SET_RUNTIME  0x13  // [0x13, hours, minutes]
#define HUB_CMD_GET_STATUS   0xFF

class HubBLE {
public:
  HubBLE();

  void init();
  bool isClientConnected() const;

  // Push current BedJet status to connected phone/bridge
  void sendStatus(const BedJetStatus& status);

  // Returns true if a new command has arrived — caller pops it via getPendingCommand()
  bool hasPendingCommand() const;
  uint8_t getPendingCmd() const;
  const uint8_t* getPendingPayload() const;
  uint8_t getPendingPayloadLen() const;
  void clearPendingCommand();

private:
  BLEServer*          _server;
  BLECharacteristic*  _cmdChar;
  BLECharacteristic*  _statusChar;

  bool _clientConnected;

  volatile bool   _pendingCmd;
  uint8_t         _pendingCmdByte;
  uint8_t         _pendingPayload[32];
  volatile uint8_t _pendingPayloadLen;

  friend class HubServerCallbacks;
  friend class HubCmdCallbacks;
};

// Global instance pointer for BLE callbacks (ESP32 Bluedroid pattern — matches bedjet_ble.h)
extern HubBLE* g_hubBLE;

#endif // HUB_BLE_H
