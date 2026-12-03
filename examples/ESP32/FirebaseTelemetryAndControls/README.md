# ESP32 Firebase telemetry and controls (PlatformIO)

This is the PlatformIO project for the complete SwitchLinkClient Firebase example.
It exercises variable, getter and manual sensors, plus variable, callback and
manual controls against Firebase Realtime Database.

## Setup

1. Copy `include/secrets.h.example` to `include/secrets.h`.
2. Fill in Wi-Fi credentials, Firebase Web API key, RTDB URL and the device
   account's Email/Password credentials.
3. Enable Email/Password in Firebase Authentication and configure RTDB rules
   to permit the device account to read and write its device data path.
4. Open this directory as the PlatformIO project in VS Code, or run the
   commands below from this directory.

## Build and upload

```sh
pio run
pio run -t upload
pio device monitor
```

Default target: `esp32dev` (Espressif ESP32 Dev Module), serial monitor:
115200 baud.

The project resolves SwitchLinkClient from the repository root using a local
PlatformIO dependency and pins Mobizt FirebaseClient to 2.2.13.

## Firebase paths

- Telemetry: `/devicePowerMonitor/data/w_voltage`,
  `/devicePowerMonitor/data/w_frequency`, and `w_ambient`.
- Controls: `/devicePowerMonitor/data/r_relay`,
  `r_relayCallback`, and `r_manualRelay`.

Voltage is simulated so telemetry changes without a physical sensor. The
callback control drives GPIO25. The manual control is printed to Serial.

## TLS

The example uses `setInsecure()` for initial development/testing only.
Configure certificate validation before deploying a device.
