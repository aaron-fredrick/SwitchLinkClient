# SwitchLinkClient

An open-source C++ client library for connecting embedded devices to the ThingsInNet SwitchLink mobile application through Firebase Realtime Database.

> **Status:** Initial project scaffold. The public API and backend integration are under development.

## Goals

- Provide a fluent, builder-style API for registering device telemetry and controls.
- Follow the SwitchLink Firebase Realtime Database naming convention.
- Use the same Firebase library referenced by the SwitchLink tutorial: [Mobizt FirebaseClient](https://github.com/mobizt/FirebaseClient).
- Support Arduino IDE and PlatformIO from one shared source tree.
- Keep application code independent of Firebase-specific implementation details.
- Support ESP32, ESP8266, STM32 and other compatible 32-bit Arduino targets where the underlying network and TLS stack are supported.

## Important platform limitation

The current Mobizt **FirebaseClient 2.x** documentation lists ESP8266, ESP32 and 32-bit MCUs as supported, and explicitly excludes Atmel AVR. STM32 support is listed in its Arduino library metadata, but a working network client and TLS implementation are still required.

Therefore:

- **ESP32 / ESP8266:** primary targets.
- **STM32:** target where a supported Arduino core, network interface and TLS client are available.
- **AVR (Uno / Mega / classic Nano):** not a direct FirebaseClient 2.x target. AVR support will require a network coprocessor/bridge (recommended) or a separately evaluated legacy/REST backend. The library will not claim native AVR Firebase support until it is implemented and tested.

See the FirebaseClient [supported devices and installation notes](https://github.com/mobizt/FirebaseClient#supported-devices).

## SwitchLink data convention

The SwitchLink tutorial uses the device data path:

`/<device-name>/data/`

The prefixes identify the direction of data flow:

- **`w_` — device writes:** the device publishes telemetry to Firebase, which the app displays as read-only values.
- **`r_` — app writes:** the app writes control values to Firebase, which the device reads and applies.

Example:

```json
{
  "devicePowerMonitor": {
    "data": {
      "w_voltage": 230.4,
      "w_current": 2.1,
      "r_relay": true
    }
  }
}
```

In the public API, use semantic names such as `voltage` and `relay`. The library adds the appropriate prefix and device path internally. Application code should not need to construct Firebase paths or prefixes manually.

Reference: [SwitchLink Setup Tutorial](https://switchlink.thingsinnet.com/tutorial/).

## Intended API shape

The following is an API direction, not yet a complete implementation:

```cpp
#include <SwitchLinkClient.h>

SwitchLinkClient switchlink;

float voltage = 0.0f;
bool relayState = false;

void onRelayCommand(bool state) {
    // Apply the requested state to the hardware.
}

void setup() {
    switchlink
        .begin("devicePowerMonitor")
        .firebase()
            .apiKey(FIREBASE_API_KEY)
            .databaseUrl(FIREBASE_DATABASE_URL)
            .email(FIREBASE_USER_EMAIL)
            .password(FIREBASE_USER_PASSWORD)
        .sensors()
            .add("voltage", voltage)       // Publishes as w_voltage
            .label("Line Voltage")
            .unit("V")
        .controls()
            .add<bool>("relay", onRelayCommand) // Receives as r_relay
        .connect();
}

void loop() {
    switchlink.loop();
}
```

The final API may adjust chaining boundaries to keep builder lifetimes and ownership clear. Labels and units are local metadata unless SwitchLink is confirmed to consume a documented metadata format.

## Planned structure

```text
SwitchLinkClient/
├── src/
│   ├── SwitchLinkClient.h
│   ├── SwitchLinkClient.cpp
│   ├── core/
│   ├── builders/
│   └── backends/
├── examples/
├── test/
├── library.json
├── library.properties
└── README.md
```

## Dependencies

- [FirebaseClient by Mobizt](https://github.com/mobizt/FirebaseClient)
- The network/TLS client appropriate for the target board (for example, WiFi on ESP32).

The exact FirebaseClient version and target-specific dependency configuration will be pinned in the implementation once the integration is compiled against the selected release.

## Build environments

The library is intended to be installable through:

- Arduino IDE Library Manager / ZIP installation.
- PlatformIO Library Dependency Finder.

The same `src/` implementation will be used by both environments.

## Security

Do not commit Firebase API keys, user passwords, Wi-Fi credentials or private certificates. Examples will use a separate, ignored `secrets.h` file. Firebase Realtime Database security rules must be configured for production; test-mode rules are not suitable for deployment.

## License

TBD.
