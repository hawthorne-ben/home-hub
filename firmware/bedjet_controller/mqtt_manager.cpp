/*
 * MQTT Manager — Implementation
 */

#include "mqtt_manager.h"
#include <Arduino.h>

BedJetBLE* g_mqttBedjet = nullptr;

MQTTManager::MQTTManager()
  : _client(_wifiClient), _port(1883), _lastReconnectMs(0) {
  _broker[0] = '\0';
}

void MQTTManager::init(const char* broker, uint16_t port) {
  strncpy(_broker, broker, sizeof(_broker) - 1);
  _broker[sizeof(_broker) - 1] = '\0';
  _port = port;

  _client.setServer(_broker, _port);
  _client.setCallback(_onMessage);
  _client.setKeepAlive(60);

  Serial.printf("[MQTT] Configured — broker: %s:%d\n", _broker, _port);
}

bool MQTTManager::isConnected() const {
  return _client.connected();
}

bool MQTTManager::_reconnect() {
  String clientId = String("bedjet-hub-") + String((uint32_t)ESP.getEfuseMac(), HEX);

  Serial.printf("[MQTT] Connecting to %s as %s...\n", _broker, clientId.c_str());

  bool ok = _client.connect(
    clientId.c_str(),
    nullptr, nullptr,               // no auth
    MQTT_TOPIC_PREFIX "/availability",
    0, true,                        // LWT: retain, QoS 0
    "offline"
  );

  if (!ok) {
    Serial.printf("[MQTT] Connect failed, rc=%d\n", _client.state());
    return false;
  }

  Serial.println("[MQTT] Connected");
  _client.publish(MQTT_TOPIC_PREFIX "/availability", "online", true);

  _client.subscribe(MQTT_TOPIC_PREFIX "/set/mode");
  _client.subscribe(MQTT_TOPIC_PREFIX "/set/temp_f");
  _client.subscribe(MQTT_TOPIC_PREFIX "/set/fan_pct");
  _client.subscribe(MQTT_TOPIC_PREFIX "/set/preset");
  _client.subscribe(MQTT_TOPIC_PREFIX "/set/runtime");

  return true;
}

void MQTTManager::tick(BedJetBLE& bedjet) {
  g_mqttBedjet = &bedjet;

  if (!_client.connected()) {
    // Throttle reconnect attempts to once per 5 seconds
    if (millis() - _lastReconnectMs >= 5000) {
      _lastReconnectMs = millis();
      _reconnect();
    }
    return;
  }

  _client.loop();
}

void MQTTManager::publishStatus(const BedJetStatus& s) {
  if (!_client.connected()) return;

  static const char* modeNames[] = {"off", "heat", "turbo", "extht", "cool", "dry", "wait"};
  const char* mode = (s.mode <= 6) ? modeNames[s.mode] : "unknown";

  uint8_t tempF   = BedJetBLE::decodeTempF(s.temp_wire);
  uint8_t actualF = BedJetBLE::decodeTempF(s.actual_wire);
  uint8_t ambF    = BedJetBLE::decodeTempF(s.ambient_wire);
  uint8_t fanPct  = (s.fan_step + 1) * 5;

  char buf[256];
  snprintf(buf, sizeof(buf),
    "{\"mode\":\"%s\","
    "\"target_temp_f\":%d,"
    "\"actual_temp_f\":%d,"
    "\"ambient_temp_f\":%d,"
    "\"fan_pct\":%d,"
    "\"time_remaining\":\"%02d:%02d:%02d\","
    "\"beeps_muted\":%s}",
    mode, tempF, actualF, ambF, fanPct,
    s.hours_left, s.minutes_left, s.seconds_left,
    s.beeps_muted ? "true" : "false"
  );

  _client.publish(MQTT_TOPIC_PREFIX "/status", buf, true);
}

void MQTTManager::publishAvailability(bool online) {
  if (!_client.connected()) return;
  _client.publish(MQTT_TOPIC_PREFIX "/availability", online ? "online" : "offline", true);
}

// ===== Incoming command handler =====

void MQTTManager::_onMessage(const char* topic, byte* payload, unsigned int len) {
  if (!g_mqttBedjet || !g_mqttBedjet->isConnected()) return;

  // Null-terminate the payload for safe string ops
  char msg[64];
  size_t copyLen = min((unsigned int)(sizeof(msg) - 1), len);
  memcpy(msg, payload, copyLen);
  msg[copyLen] = '\0';

  // Trim trailing whitespace/newlines
  for (int i = (int)copyLen - 1; i >= 0 && (msg[i] == '\n' || msg[i] == '\r' || msg[i] == ' '); i--) {
    msg[i] = '\0';
  }

  Serial.printf("[MQTT] %s → %s\n", topic, msg);

  String t(topic);

  if (t.endsWith("/set/mode")) {
    if      (strcmp(msg, "off")   == 0) g_mqttBedjet->sendOff();
    else if (strcmp(msg, "cool")  == 0) g_mqttBedjet->sendCool();
    else if (strcmp(msg, "heat")  == 0) g_mqttBedjet->sendHeat();
    else if (strcmp(msg, "turbo") == 0) g_mqttBedjet->sendTurbo();
    else if (strcmp(msg, "dry")   == 0) g_mqttBedjet->sendDry();
    else if (strcmp(msg, "extht") == 0) g_mqttBedjet->sendExtendedHeat();

  } else if (t.endsWith("/set/temp_f")) {
    int f = atoi(msg);
    if (f >= BEDJET_TEMP_MIN_F && f <= BEDJET_TEMP_MAX_F) {
      g_mqttBedjet->sendTempF((uint8_t)f);
    }

  } else if (t.endsWith("/set/fan_pct")) {
    int pct = atoi(msg);
    pct = constrain(pct, 5, 100);
    uint8_t step = (uint8_t)((pct / 5) - 1);
    g_mqttBedjet->sendFanStep(step);

  } else if (t.endsWith("/set/preset")) {
    if      (strcmp(msg, "m1") == 0) g_mqttBedjet->sendPreset(BEDJET_BTN_M1);
    else if (strcmp(msg, "m2") == 0) g_mqttBedjet->sendPreset(BEDJET_BTN_M2);
    else if (strcmp(msg, "m3") == 0) g_mqttBedjet->sendPreset(BEDJET_BTN_M3);

  } else if (t.endsWith("/set/runtime")) {
    // Expects "HH:MM"
    int h = 0, m = 0;
    if (sscanf(msg, "%d:%d", &h, &m) == 2) {
      g_mqttBedjet->sendRuntime((uint8_t)h, (uint8_t)m);
    }
  }
}
