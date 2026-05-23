/*
 * Hub BLE Server — Implementation
 */

#include "hub_ble.h"
#include <Arduino.h>

// ===== Server connection callbacks =====

class HubServerCallbacks : public BLEServerCallbacks {
public:
  void onConnect(BLEServer* server) override {
    if (g_hubBLE) g_hubBLE->_clientConnected = true;
    Serial.println("[HUB] Client connected");
  }
  void onDisconnect(BLEServer* server) override {
    if (g_hubBLE) g_hubBLE->_clientConnected = false;
    server->startAdvertising();
    Serial.println("[HUB] Client disconnected — re-advertising");
  }
};

// ===== Command characteristic write callback =====

class HubCmdCallbacks : public BLECharacteristicCallbacks {
public:
  void onWrite(BLECharacteristic* ch) override {
    if (!g_hubBLE) return;
    std::string val = ch->getValue();
    if (val.empty()) return;

    g_hubBLE->_pendingCmdByte    = (uint8_t)val[0];
    uint8_t payloadLen = (uint8_t)min((int)val.size() - 1, 32);
    memcpy(g_hubBLE->_pendingPayload, val.c_str() + 1, payloadLen);
    g_hubBLE->_pendingPayloadLen = payloadLen;
    g_hubBLE->_pendingCmd        = true;
  }
};

// ===== Global pointer =====

HubBLE* g_hubBLE = nullptr;

// ===== HubBLE =====

HubBLE::HubBLE()
  : _server(nullptr), _cmdChar(nullptr), _statusChar(nullptr),
    _clientConnected(false), _pendingCmd(false),
    _pendingCmdByte(0), _pendingPayloadLen(0) {}

void HubBLE::init() {
  g_hubBLE = this;

  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new HubServerCallbacks());
  _server = server;

  BLEService* svc = server->createService(OUR_SERVICE_UUID);

  _cmdChar = svc->createCharacteristic(OUR_CMD_CHAR_UUID, BLECharacteristic::PROPERTY_WRITE);
  _cmdChar->setCallbacks(new HubCmdCallbacks());

  _statusChar = svc->createCharacteristic(
    OUR_STATUS_CHAR_UUID,
    BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY
  );
  _statusChar->addDescriptor(new BLE2902());

  svc->start();

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(OUR_SERVICE_UUID);
  adv->setScanResponse(true);
  BLEDevice::startAdvertising();

  Serial.printf("[HUB] BLE server advertising as \"%s\"\n", OUR_DEVICE_NAME);
}

bool HubBLE::isClientConnected() const { return _clientConnected; }

void HubBLE::sendStatus(const BedJetStatus& status) {
  if (!_statusChar) return;

  // Compact binary status: [valid, mode, fan_step, temp_f, actual_f, ambient_f, h, m, s, beeps_muted]
  uint8_t buf[10] = {
    status.valid ? 1u : 0u,
    status.mode,
    status.fan_step,
    BedJetBLE::decodeTempF(status.temp_wire),
    BedJetBLE::decodeTempF(status.actual_wire),
    BedJetBLE::decodeTempF(status.ambient_wire),
    status.hours_left,
    status.minutes_left,
    status.seconds_left,
    status.beeps_muted ? 1u : 0u,
  };

  _statusChar->setValue(buf, sizeof(buf));
  if (_clientConnected) {
    _statusChar->notify();
  }
}

bool HubBLE::hasPendingCommand() const    { return _pendingCmd; }
uint8_t HubBLE::getPendingCmd() const     { return _pendingCmdByte; }
const uint8_t* HubBLE::getPendingPayload() const { return _pendingPayload; }
uint8_t HubBLE::getPendingPayloadLen() const      { return _pendingPayloadLen; }
void HubBLE::clearPendingCommand()        { _pendingCmd = false; }
