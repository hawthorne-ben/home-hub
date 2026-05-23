/*
 * BedJet BLE Client — Implementation
 */

#include "bedjet_ble.h"
#include <Arduino.h>

BedJetBLE* g_bedjetBLE = nullptr;

// ===== Scan callbacks — find BedJet peripheral =====

class BedJetScanCallbacks : public BLEAdvertisedDeviceCallbacks {
public:
  void onResult(BLEAdvertisedDevice device) override {
    if (!device.haveName()) return;
    std::string name = device.getName();
    if (name.rfind(BEDJET_DEVICE_PREFIX, 0) != 0) return;

    Serial.printf("[SCAN] Found: %s (%s)\n", name.c_str(), device.getAddress().toString().c_str());
    BLEDevice::getScan()->stop();

    if (g_bedjetBLE) {
      g_bedjetBLE->_targetAddress = device.getAddress();
      g_bedjetBLE->_targetName    = name;
      g_bedjetBLE->_foundDevice   = true;
      g_bedjetBLE->_connectPending = true;
    }
  }
};

// ===== Client connection callbacks =====

class BedJetClientCallbacks : public BLEClientCallbacks {
public:
  void onConnect(BLEClient* client) override {
    Serial.println("[BLE] Connected to BedJet");
  }

  void onDisconnect(BLEClient* client) override {
    Serial.println("[BLE] Disconnected from BedJet");
    if (g_bedjetBLE) {
      g_bedjetBLE->_connected    = false;
      g_bedjetBLE->_foundDevice  = false;
      g_bedjetBLE->_status.valid = false;
    }
  }
};

// ===== BedJetBLE =====

BedJetBLE::BedJetBLE()
  : _client(nullptr), _service(nullptr),
    _statusChar(nullptr), _cmdChar(nullptr),
    _connected(false), _foundDevice(false), _connectPending(false) {
  _status = {};
}

void BedJetBLE::init() {
  g_bedjetBLE = this;
  BLEDevice::init(OUR_DEVICE_NAME);
  Serial.println("[BLE] Initialized");
}

void BedJetBLE::startScan() {
  Serial.printf("[SCAN] Scanning %ds for \"%s\"...\n", BLE_SCAN_DURATION_SEC, BEDJET_DEVICE_PREFIX);
  _foundDevice   = false;
  _connectPending = false;

  BLEScan* scan = BLEDevice::getScan();
  scan->setAdvertisedDeviceCallbacks(new BedJetScanCallbacks(), true);
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(99);
  scan->start(BLE_SCAN_DURATION_SEC, false);
}

void BedJetBLE::tick() {
  if (_connectPending && !_connected) {
    _connectPending = false;
    _connect();
  }
}

bool BedJetBLE::isConnected()    const { return _connected; }
bool BedJetBLE::hasFoundDevice() const { return _foundDevice; }
const BedJetStatus& BedJetBLE::getStatus() const { return _status; }

// ===== Private helpers =====

bool BedJetBLE::_connect() {
  Serial.printf("[BLE] Connecting to %s...\n", _targetAddress.toString().c_str());

  if (_client) {
    delete _client;
    _client = nullptr;
  }

  _client = BLEDevice::createClient();
  _client->setClientCallbacks(new BedJetClientCallbacks());

  if (!_client->connect(_targetAddress)) {
    Serial.println("[BLE] connect() failed");
    return false;
  }

  _service = _client->getService(BEDJET_SERVICE_UUID);
  if (!_service) {
    Serial.println("[BLE] BedJet service not found — wrong device?");
    _client->disconnect();
    return false;
  }

  _cmdChar = _service->getCharacteristic(BEDJET_CMD_CHAR_UUID);
  if (!_cmdChar) {
    Serial.println("[BLE] Command characteristic not found");
    _client->disconnect();
    return false;
  }

  if (!_subscribeStatus()) {
    _client->disconnect();
    return false;
  }

  _connected = true;
  Serial.println("[BLE] Ready");
  return true;
}

bool BedJetBLE::_subscribeStatus() {
  _statusChar = _service->getCharacteristic(BEDJET_STATUS_CHAR_UUID);
  if (!_statusChar) {
    Serial.println("[BLE] Status characteristic not found");
    return false;
  }

  if (!_statusChar->canNotify()) {
    Serial.println("[BLE] Status characteristic cannot notify");
    return false;
  }

  _statusChar->registerForNotify(_onNotify);
  return true;
}

void BedJetBLE::_disconnect() {
  if (_client && _client->isConnected()) {
    _client->disconnect();
  }
  _connected    = false;
  _status.valid = false;
}

bool BedJetBLE::_writeCmd(const uint8_t* data, size_t len) {
  if (!_connected || !_cmdChar) return false;
  _cmdChar->writeValue(const_cast<uint8_t*>(data), len, false);
  return true;
}

// ===== Notification handler =====

void BedJetBLE::_onNotify(BLERemoteCharacteristic* ch, uint8_t* data, size_t len, bool notify) {
  if (g_bedjetBLE) g_bedjetBLE->_handleStatus(data, len);
}

void BedJetBLE::_handleStatus(uint8_t* data, size_t len) {
  if (len < BEDJET_STATUS_MIN_LEN) return;
  if (data[0] != BEDJET_STATUS_MAGIC) return;

  // Packet type 0x01 = status, 0x02 = debug
  if (data[2] != 0x01) return;

  _status.hours_left   = data[4];
  _status.minutes_left = data[5];
  _status.seconds_left = data[6];
  _status.actual_wire  = data[7];
  _status.temp_wire    = data[8];
  _status.mode         = data[9];
  _status.fan_step     = data[10];
  if (len > 17) _status.ambient_wire = data[17];
  if (len > 26) _status.beeps_muted  = (data[26] & 0x01) != 0;
  _status.valid = true;
}

// ===== Temperature encoding =====
// Non-linear half-degree mapping: offset = temp_f - 66; wire = offset + (offset/9) + 0x26
uint8_t BedJetBLE::encodeTempF(uint8_t fahrenheit) {
  uint8_t f = constrain(fahrenheit, BEDJET_TEMP_MIN_F, BEDJET_TEMP_MAX_F);
  int offset = f - BEDJET_TEMP_MIN_F;
  return (uint8_t)(offset + (offset / 9) + BEDJET_TEMP_MIN_WIRE);
}

uint8_t BedJetBLE::decodeTempF(uint8_t wire_byte) {
  int offset = wire_byte - BEDJET_TEMP_MIN_WIRE;
  return (uint8_t)((offset + BEDJET_TEMP_MIN_F) - (offset / 9));
}

// ===== Public command methods =====

bool BedJetBLE::sendOff()          { uint8_t c[] = {BEDJET_CMD_BUTTON, BEDJET_BTN_OFF};   return _writeCmd(c, 2); }
bool BedJetBLE::sendCool()         { uint8_t c[] = {BEDJET_CMD_BUTTON, BEDJET_BTN_COOL};  return _writeCmd(c, 2); }
bool BedJetBLE::sendHeat()         { uint8_t c[] = {BEDJET_CMD_BUTTON, BEDJET_BTN_HEAT};  return _writeCmd(c, 2); }
bool BedJetBLE::sendTurbo()        { uint8_t c[] = {BEDJET_CMD_BUTTON, BEDJET_BTN_TURBO}; return _writeCmd(c, 2); }
bool BedJetBLE::sendDry()          { uint8_t c[] = {BEDJET_CMD_BUTTON, BEDJET_BTN_DRY};   return _writeCmd(c, 2); }
bool BedJetBLE::sendExtendedHeat() { uint8_t c[] = {BEDJET_CMD_BUTTON, BEDJET_BTN_EXTHT}; return _writeCmd(c, 2); }

bool BedJetBLE::sendPreset(uint8_t preset_btn) {
  uint8_t c[] = {BEDJET_CMD_BUTTON, preset_btn};
  return _writeCmd(c, 2);
}

bool BedJetBLE::sendFanStep(uint8_t step) {
  uint8_t s = constrain(step, 0, BEDJET_FAN_STEPS - 1);
  uint8_t c[] = {BEDJET_CMD_SET_FAN, s};
  return _writeCmd(c, 2);
}

bool BedJetBLE::sendTempF(uint8_t fahrenheit) {
  uint8_t c[] = {BEDJET_CMD_SET_TEMP, encodeTempF(fahrenheit)};
  return _writeCmd(c, 2);
}

bool BedJetBLE::sendRuntime(uint8_t hours, uint8_t minutes) {
  uint8_t c[] = {BEDJET_CMD_SET_RUNTIME, hours, minutes};
  return _writeCmd(c, 3);
}

bool BedJetBLE::syncClock(uint8_t hour, uint8_t minute) {
  uint8_t c[] = {BEDJET_CMD_SET_CLOCK, hour, minute};
  return _writeCmd(c, 3);
}

bool BedJetBLE::requestStatus() {
  uint8_t c[] = {BEDJET_CMD_STATUS_REQ};
  return _writeCmd(c, 1);
}
