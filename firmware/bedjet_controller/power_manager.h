/*
 * Power Manager
 *
 * Drives the onboard WS2812 NeoPixel status LED.
 * No battery circuit on this hub (USB-powered), so no voltage monitoring.
 */

#ifndef POWER_MANAGER_H
#define POWER_MANAGER_H

#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include "config.h"

class PowerManager {
public:
  PowerManager();

  void init();
  void updateLED(DeviceState state, bool bedjetConnected);

private:
  Adafruit_NeoPixel _pixel;
  unsigned long     _lastBlink;
  bool              _ledOn;

  void _setColor(uint8_t r, uint8_t g, uint8_t b);
  void _blink(uint8_t r, uint8_t g, uint8_t b, unsigned long intervalMs);
};

#endif // POWER_MANAGER_H
