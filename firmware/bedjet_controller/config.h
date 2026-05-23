/*
 * BedJet Controller Configuration
 * ESP32-S3 Mini — BLE central connecting to BedJet V3
 *
 * All constants, pin assignments, and BedJet protocol definitions.
 */

#ifndef CONFIG_H
#define CONFIG_H

// ===== Firmware Version =====
#define FIRMWARE_VERSION "1.0.0"

// ===== BedJet BLE Protocol =====
// BedJet V3 advertises with local name starting with "BEDJET"
#define BEDJET_DEVICE_PREFIX     "BEDJET"

// All UUIDs share base: xxxxxxxx-bed0-0080-aa55-4265644a6574 ("BedJet" in ASCII)
#define BEDJET_SERVICE_UUID      "00001000-bed0-0080-aa55-4265644a6574"
#define BEDJET_STATUS_CHAR_UUID  "00002000-bed0-0080-aa55-4265644a6574"  // notify + read
#define BEDJET_NAME_CHAR_UUID    "00002001-bed0-0080-aa55-4265644a6574"  // read
#define BEDJET_CMD_CHAR_UUID     "00002004-bed0-0080-aa55-4265644a6574"  // write no response

// ===== BedJet Command Bytes =====
#define BEDJET_CMD_BUTTON        0x01  // Simulate button press — second byte is BUTTON_ID
#define BEDJET_CMD_SET_RUNTIME   0x02  // [hours, minutes] — set remaining run time
#define BEDJET_CMD_SET_TEMP      0x03  // [temp_byte] — set target temp (encoded)
#define BEDJET_CMD_STATUS_REQ    0x06  // Request status notification
#define BEDJET_CMD_SET_FAN       0x07  // [fan_step 0–19] — set fan speed
#define BEDJET_CMD_SET_CLOCK     0x08  // [hour, minute] — sync device clock

// ===== BedJet Button IDs (used with BEDJET_CMD_BUTTON) =====
// Modes
#define BEDJET_BTN_OFF           0x01
#define BEDJET_BTN_COOL          0x02
#define BEDJET_BTN_HEAT          0x03
#define BEDJET_BTN_TURBO         0x04
#define BEDJET_BTN_DRY           0x05
#define BEDJET_BTN_EXTHT         0x06
// Memory presets
#define BEDJET_BTN_M1            0x20
#define BEDJET_BTN_M2            0x21
#define BEDJET_BTN_M3            0x22
// Fan relative
#define BEDJET_BTN_FAN_UP        0x10
#define BEDJET_BTN_FAN_DOWN      0x11
// Temp relative (°F units)
#define BEDJET_BTN_TEMP_UP_F     0x14
#define BEDJET_BTN_TEMP_DOWN_F   0x15
// Misc
#define BEDJET_BTN_MUTE          0x48
#define BEDJET_BTN_UNMUTE        0x49
#define BEDJET_BTN_CELSIUS       0x4B

// ===== BedJet Status Packet =====
// Received on status characteristic notifications (magic byte 0x56 = V3)
#define BEDJET_STATUS_MAGIC      0x56
#define BEDJET_STATUS_MIN_LEN    20

// Operating modes in status byte [9]
#define BEDJET_MODE_STANDBY      0
#define BEDJET_MODE_HEAT         1
#define BEDJET_MODE_TURBO        2
#define BEDJET_MODE_EXTHT        3
#define BEDJET_MODE_COOL         4
#define BEDJET_MODE_DRY          5
#define BEDJET_MODE_WAIT         6  // Biorhythm pause

// Temperature encoding range (wire byte 0x26–0x58 = 66–104°F)
#define BEDJET_TEMP_MIN_F        66
#define BEDJET_TEMP_MAX_F        104
#define BEDJET_TEMP_MIN_WIRE     0x26
#define BEDJET_TEMP_MAX_WIRE     0x58

// Fan speed: 20 discrete steps 0–19 (each step = 5%)
#define BEDJET_FAN_STEPS         20

// ===== WiFi / MQTT =====
// WiFi credentials are stored in NVS — set once via Serial provisioning command.
// MQTT broker is typically the Home Assistant host on your LAN.
#define WIFI_CONNECT_TIMEOUT_MS  10000
#define MQTT_BROKER              "homeassistant.local"  // Change to HA IP if mDNS unreliable
#define MQTT_PORT                1883
#define MQTT_TOPIC_PREFIX        "bedjet"               // All topics: bedjet/status, bedjet/set/mode, etc.

// ===== Our BLE Server (for Google Home / Matter bridge) =====
#define OUR_DEVICE_NAME          "BedJet-Hub"
#define OUR_SERVICE_UUID         "12340000-abcd-ef01-2345-6789abcdef00"
#define OUR_CMD_CHAR_UUID        "12340001-abcd-ef01-2345-6789abcdef00"  // write
#define OUR_STATUS_CHAR_UUID     "12340002-abcd-ef01-2345-6789abcdef00"  // notify + read

// ===== Hardware Pin Assignments (ESP32-S3 Mini / ESP32-S3-Zero) =====
#define STATUS_LED_PIN           21   // Onboard WS2812 NeoPixel
#define USER_BUTTON_PIN          0    // BOOT button (active low, internal pullup)

// ===== Timing =====
#define BLE_SCAN_DURATION_SEC    10   // Seconds to scan before retry
#define BLE_RECONNECT_DELAY_MS   5000
#define STATUS_POLL_INTERVAL_MS  5000 // How often to request BedJet status
#define LED_BLINK_SCANNING       1000
#define LED_BLINK_CONNECTED      3000
#define LED_BLINK_ERROR          200

// ===== Button =====
#define BUTTON_DEBOUNCE_MS       50
#define BUTTON_LONG_PRESS_MS     2000

// ===== Device State =====
enum DeviceState : int {
  STATE_SCANNING,    // Searching for BedJet
  STATE_CONNECTING,  // Found, attempting connection
  STATE_CONNECTED,   // Connected and ready
  STATE_ERROR,       // Unrecoverable error — will retry
};

#endif // CONFIG_H
