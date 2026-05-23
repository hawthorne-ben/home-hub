/*
 * MQTT Manager
 *
 * Publishes BedJet status to Home Assistant and subscribes to command topics.
 * Uses PubSubClient library. Non-blocking — call tick() from loop().
 *
 * Topics (configurable via MQTT_TOPIC_PREFIX in config.h):
 *   bedjet/status       → published JSON status every STATUS_POLL_INTERVAL_MS
 *   bedjet/availability → "online" / "offline" (LWT)
 *   bedjet/set/mode     ← subscribed — "off" | "cool" | "heat" | "turbo" | "dry" | "extht"
 *   bedjet/set/temp_f   ← subscribed — integer 66–104
 *   bedjet/set/fan_pct  ← subscribed — integer 5–100 (rounded to nearest 5)
 *   bedjet/set/preset   ← subscribed — "m1" | "m2" | "m3"
 *   bedjet/set/runtime  ← subscribed — "HH:MM" e.g. "02:30"
 */

#ifndef MQTT_MANAGER_H
#define MQTT_MANAGER_H

#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFiClient.h>
#include "config.h"
#include "bedjet_ble.h"

class MQTTManager {
public:
  MQTTManager();

  void init(const char* broker, uint16_t port);
  void tick(BedJetBLE& bedjet);

  bool isConnected() const;

  // Publish current status — called from main loop on interval
  void publishStatus(const BedJetStatus& status);

  // Publish availability (call on BedJet connect/disconnect)
  void publishAvailability(bool online);

private:
  WiFiClient   _wifiClient;
  PubSubClient _client;

  char _broker[64];
  uint16_t _port;
  unsigned long _lastReconnectMs;

  bool _reconnect();

  // Callback trampoline — PubSubClient requires a static function
  static void _onMessage(const char* topic, byte* payload, unsigned int len);
};

// Global bedjet pointer for MQTT callback — set in MQTTManager::tick()
extern BedJetBLE* g_mqttBedjet;

#endif // MQTT_MANAGER_H
