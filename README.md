# BedJet Hub

ESP32-S3 Mini firmware that bridges a **BedJet V3** to **Google Home** via Home Assistant and MQTT. Replaces the physical remote with automations, voice control, and scheduled presets.

## How It Works

```
BedJet V3
    ↕  BLE (ESP32 is central/client)
[ESP32-S3 Mini]
    ↕  WiFi / MQTT
Home Assistant  ←→  Google Home
```

1. The ESP32 scans for and connects to the BedJet V3 over BLE (acting as the client — same role as the phone app).
2. It connects to your LAN over WiFi and publishes BedJet status to an MQTT broker every 5 seconds.
3. It subscribes to MQTT command topics — Home Assistant publishes there, the ESP32 forwards the command to the BedJet over BLE.
4. Home Assistant exposes the MQTT climate entity to Google Home, enabling voice control and automations.

A BLE GATT fallback server (`BedJet-Hub`) is also advertised for direct phone control when WiFi isn't needed.

> **One BLE connection limit**: The BedJet V3 only allows one BLE central at a time. When this hub is connected, the official BedJet app will be dropped. Since you don't use the official app, this isn't a problem.

---

## Firmware Structure

```
firmware/bedjet_controller/
├── bedjet_controller.ino  # Arduino entry point — setup() and loop() only
├── config.h               # All constants, pins, BedJet protocol, MQTT topics
├── bedjet_ble.h/cpp       # BLE central — scan, connect, command BedJet V3
├── hub_ble.h/cpp          # BLE peripheral — GATT fallback for direct phone control
├── wifi_manager.h/cpp     # WiFi connect + NVS credential storage
├── mqtt_manager.h/cpp     # PubSubClient wrapper — publish status, subscribe commands
└── power_manager.h/cpp    # WS2812 status LED

home-assistant/
└── bedjet.yaml            # MQTT climate entity + sensors for Home Assistant
```

---

## Setup

### 1. Arduino IDE

**Board package**: Add `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json` to Preferences → Additional Board URLs. Then install `esp32 by Espressif`.

**Board settings**:
- Board: **ESP32S3 Dev Module**
- USB CDC on Boot: **Enabled** (required for Serial provisioning)
- Flash Size: **4MB**
- Partition Scheme: **Default 4MB**

**Libraries** (Sketch → Include Library → Manage Libraries):

| Library | Version |
|---------|---------|
| Adafruit NeoPixel | ≥ 1.12 |
| PubSubClient | ≥ 2.8 |

BLE libraries (`BLEDevice`, `BLEClient`, etc.) ship with the ESP32 Arduino core — no separate install.

### 2. Flash

Open `firmware/bedjet_controller/bedjet_controller.ino`, select your port, and upload.

### 3. Provision WiFi

Open Serial Monitor (115200 baud). Send:

```
WIFI:your_network_name:your_password
```

Credentials are saved to NVS (survives reboots and reflashes). Reboot the ESP32 after provisioning.

### 4. Configure MQTT broker

Edit `config.h` before flashing:

```c
#define MQTT_BROKER  "192.168.1.x"   // Your Home Assistant IP (or homeassistant.local)
#define MQTT_PORT    1883
```

Home Assistant's Mosquitto add-on works out of the box with no auth on the local network. If you've set up MQTT auth, you'll need to add username/password fields to `MQTTManager::_reconnect()` in `mqtt_manager.cpp`.

### 5. Home Assistant

Install the **Mosquitto broker** add-on in Home Assistant if you haven't already.

Copy `home-assistant/bedjet.yaml` into your HA config. The easiest integration point:

```yaml
# configuration.yaml
mqtt:
  - climate: !include_dir_merge_list mqtt/
```

Put `bedjet.yaml` in `config/mqtt/bedjet.yaml`, then restart HA. The BedJet climate entity appears under **Settings → Devices & Services → MQTT**.

### 6. Google Home

In Home Assistant, go to **Settings → Integrations → Google Assistant** (or use the Nabu Casa cloud link). Enable the BedJet climate entity for exposure to Google Home. It appears as a thermostat — you can then use it in Google Home routines and say *"Hey Google, set BedJet to heat"*.

---

## LED Status

| Color | Pattern | Meaning |
|-------|---------|---------|
| Blue | Fast blink (1 s) | Scanning for BedJet |
| Cyan | Fast blink (300 ms) | Found BedJet, connecting |
| Green | Slow blink (3 s) | Connected to BedJet, hub ready |
| Yellow | Slow blink (3 s) | Hub running, BedJet not yet connected |
| Red | Fast blink (200 ms) | Error |

---

## MQTT Topics

| Topic | Direction | Format |
|-------|-----------|--------|
| `bedjet/status` | Published (every 5 s) | JSON (see below) |
| `bedjet/availability` | Published | `"online"` / `"offline"` |
| `bedjet/set/mode` | Subscribe | `"off"` / `"cool"` / `"heat"` / `"turbo"` / `"dry"` / `"extht"` |
| `bedjet/set/temp_f` | Subscribe | Integer 66–104 |
| `bedjet/set/fan_pct` | Subscribe | Integer 5–100 (rounded to nearest 5) |
| `bedjet/set/preset` | Subscribe | `"m1"` / `"m2"` / `"m3"` |
| `bedjet/set/runtime` | Subscribe | `"HH:MM"` e.g. `"02:30"` |

**Status JSON**:
```json
{
  "mode": "heat",
  "target_temp_f": 85,
  "actual_temp_f": 78,
  "ambient_temp_f": 68,
  "fan_pct": 50,
  "time_remaining": "01:30:00",
  "beeps_muted": false
}
```

---

## BedJet V3 BLE Protocol

All UUIDs share base `xxxxxxxx-bed0-0080-aa55-4265644a6574` ("BedJet" in ASCII).

| Characteristic | UUID | Direction |
|----------------|------|-----------|
| Service | `00001000-…` | — |
| Status | `00002000-…` | Notify + Read |
| Command | `00002004-…` | Write (no response) |

**Temperature encoding** (non-linear): `wire = (offset) + (offset / 9) + 0x26` where `offset = fahrenheit - 66`. Valid range: 66–104°F.

**Key commands** (written to `00002004`):

| Bytes | Action |
|-------|--------|
| `[0x01, 0x01]` | Off |
| `[0x01, 0x02]` | Cool |
| `[0x01, 0x03]` | Heat |
| `[0x01, 0x04]` | Turbo |
| `[0x01, 0x05]` | Dry |
| `[0x01, 0x06]` | Extended Heat |
| `[0x01, 0x20/21/22]` | Load preset M1/M2/M3 |
| `[0x03, temp]` | Set temperature (encoded) |
| `[0x07, step]` | Set fan step 0–19 (5% each) |
| `[0x02, h, m]` | Set run timer |

---

## References

- [ESPHome BedJet component](https://esphome.io/components/climate/bedjet/) — production C++ BLE implementation
- [markus1189/bedjet-re](https://github.com/markus1189/bedjet-re) — thorough reverse engineering of the Android app
- [blueharford/ha-bedjet-v3](https://github.com/blueharford/ha-bedjet-v3) — Python bleak implementation with clean constants
- [PubSubClient](https://github.com/knolleary/pubsubclient) — Arduino MQTT library
