/*
 * WiFi Manager
 *
 * Connects to WiFi and maintains the connection.
 * Credentials stored in NVS (Non-Volatile Storage) via Preferences.
 * Provisioning: write SSID+password via Serial command or BLE hub command.
 */

#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>
#include <Preferences.h>
#include "config.h"

class WiFiManager {
public:
  WiFiManager();

  void init();
  bool hasCredentials() const;

  // Non-blocking connect — call once, then poll isConnected()
  void connect();
  void disconnect();
  bool isConnected() const;

  // Call from loop() — reconnects automatically if dropped
  void tick();

  void saveCredentials(const char* ssid, const char* password);

  const char* getSSID() const { return _ssid; }

private:
  char _ssid[33];
  char _password[65];

  bool _connecting;
  unsigned long _connectStartMs;

  void _loadCredentials();
};

#endif // WIFI_MANAGER_H
