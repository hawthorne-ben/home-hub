/*
 * WiFi Manager — Implementation
 */

#include "wifi_manager.h"
#include <WiFi.h>

WiFiManager::WiFiManager()
  : _connecting(false), _connectStartMs(0) {
  _ssid[0]     = '\0';
  _password[0] = '\0';
}

void WiFiManager::init() {
  _loadCredentials();
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  Serial.printf("[WiFi] Initialized — SSID: '%s'\n", _ssid);
}

void WiFiManager::_loadCredentials() {
  Preferences prefs;
  prefs.begin("wifi", true);
  prefs.getString("ssid", _ssid, sizeof(_ssid));
  prefs.getString("pass", _password, sizeof(_password));
  prefs.end();
}

void WiFiManager::saveCredentials(const char* ssid, const char* password) {
  Preferences prefs;
  prefs.begin("wifi", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", password);
  prefs.end();

  strncpy(_ssid, ssid, sizeof(_ssid) - 1);
  _ssid[sizeof(_ssid) - 1] = '\0';
  strncpy(_password, password, sizeof(_password) - 1);
  _password[sizeof(_password) - 1] = '\0';

  Serial.printf("[WiFi] Saved credentials — SSID: '%s'\n", _ssid);
}

bool WiFiManager::hasCredentials() const {
  return strlen(_ssid) > 0;
}

void WiFiManager::connect() {
  if (!hasCredentials()) {
    Serial.println("[WiFi] No credentials — skipping connect");
    return;
  }
  Serial.printf("[WiFi] Connecting to '%s'...\n", _ssid);
  WiFi.begin(_ssid, _password);
  _connecting = true;
  _connectStartMs = millis();
}

void WiFiManager::disconnect() {
  WiFi.disconnect(true);
  _connecting = false;
}

bool WiFiManager::isConnected() const {
  return WiFi.status() == WL_CONNECTED;
}

void WiFiManager::tick() {
  if (isConnected()) {
    if (_connecting) {
      _connecting = false;
      Serial.printf("[WiFi] Connected — IP: %s\n", WiFi.localIP().toString().c_str());
    }
    return;
  }

  // Connection attempt timed out — retry
  if (_connecting && millis() - _connectStartMs > WIFI_CONNECT_TIMEOUT_MS) {
    Serial.println("[WiFi] Connect timeout — retrying...");
    WiFi.disconnect(true);
    _connecting = false;
  }

  // Reconnect if not already trying
  if (!_connecting && hasCredentials()) {
    connect();
  }
}
