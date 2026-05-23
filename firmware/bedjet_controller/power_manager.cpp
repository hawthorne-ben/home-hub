/*
 * Power Manager — Implementation
 */

#include "power_manager.h"
#include <Arduino.h>

PowerManager::PowerManager()
  : _pixel(1, STATUS_LED_PIN, NEO_GRB + NEO_KHZ800),
    _lastBlink(0), _ledOn(false) {}

void PowerManager::init() {
  _pixel.begin();
  _pixel.setBrightness(40);
  _pixel.clear();
  _pixel.show();
}

void PowerManager::updateLED(DeviceState state, bool bedjetConnected) {
  switch (state) {
    case STATE_SCANNING:
      // Fast blue pulse: searching
      _blink(0, 0, 255, LED_BLINK_SCANNING);
      break;
    case STATE_CONNECTING:
      // Fast cyan pulse: found, connecting
      _blink(0, 200, 200, 300);
      break;
    case STATE_CONNECTED:
      if (bedjetConnected) {
        // Slow green: all good
        _blink(0, 255, 0, LED_BLINK_CONNECTED);
      } else {
        // Slow yellow: hub running but BedJet not connected
        _blink(200, 200, 0, LED_BLINK_CONNECTED);
      }
      break;
    case STATE_ERROR:
      // Fast red: something went wrong
      _blink(255, 0, 0, LED_BLINK_ERROR);
      break;
  }
}

void PowerManager::_setColor(uint8_t r, uint8_t g, uint8_t b) {
  _pixel.setPixelColor(0, _pixel.Color(r, g, b));
  _pixel.show();
}

void PowerManager::_blink(uint8_t r, uint8_t g, uint8_t b, unsigned long intervalMs) {
  if (millis() - _lastBlink >= intervalMs) {
    _lastBlink = millis();
    _ledOn = !_ledOn;
    if (_ledOn) {
      _setColor(r, g, b);
    } else {
      _setColor(0, 0, 0);
    }
  }
}
