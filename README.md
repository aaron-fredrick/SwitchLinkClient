# SwitchLinkClient

An open-source C++ client library for connecting embedded devices to the ThingsInNet SwitchLink mobile application through Firebase Realtime Database.

> **Status:** Early development. The sensor-registration API is implemented locally; Firebase authentication, network transport, telemetry publishing and control handling are not implemented yet.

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

## Sensor registration

Sensors are values produced by the device and published to Firebase for display in the SwitchLink app. Every sensor registration uses the **`w_`** prefix internally.

The sensor builder currently implements three registration forms. They are alternatives; use the one that best fits how the application obtains the reading.

### 1. Register a variable

Pass an existing variable by reference:

```cpp
float voltage = 0.0f;

switchlink
    .sensors()
    .add("voltage", voltage);
```

- The library reads the variable when it prepares a telemetry update.
- If the application changes `voltage`, the next publication uses the updated value.
- The variable must remain alive for as long as it is registered. Rvalue/temporary variable registration is rejected at compile time.
- The Firebase key is generated as `w_voltage`.

This is the simplest option when the application already stores sensor readings in variables.

### 2. Register a getter callback with type deduction

Pass a callable that returns the current reading:

```cpp
switchlink
    .sensors()
    .add("voltage", []() {
        return readVoltage();
    });
```

- The library calls the getter when it needs the current value for publication.
- The return type determines the value type.
- The getter should be quick and non-blocking. Perform slow sensor conversions or bus transactions elsewhere and return the most recently acquired reading.
- The current implementation accepts ordinary function pointers and non-capturing lambdas. Capturing lambdas are not supported by this allocation-free callback form.

Use this when the value is calculated or obtained through an existing function rather than stored in a directly accessible variable.

### 3. Register a getter callback with an explicit type

Specify the value type as a template argument:

```cpp
switchlink
    .sensors()
    .add<float>("voltage", []() {
        return readVoltage();
    });
```

Here, `float` explicitly declares the sensor's value type. This is useful when you want to make the intended serialized type explicit or when the callable's return type cannot be deduced conveniently.

The returned value must be compatible with the declared type. The implementation will validate this contract rather than silently changing the value's meaning.

### Sensor registration summary

| Form | What is passed | How the current value is obtained |
|---|---|---|
| `.add("voltage", voltage)` | Variable | Read from the registered variable |
| `.add("voltage", getter)` | Getter callable | Invoke getter; deduce return type |
| `.add<float>("voltage", getter)` | Typed getter callable | Invoke getter; use explicit `float` type |

All three forms represent the same SwitchLink telemetry direction. For example, the semantic name `voltage` is published as **`w_voltage`**. The template argument describes the value type; it does not select the SwitchLink prefix.

Registration and publication are separate operations: adding a sensor registers it with the client. The client publishes its value later through its update cycle; registration itself does not trigger a Firebase write. Registration uses a fixed capacity of 16 sensors per client to avoid dynamic allocation. Names must be unique, non-empty, no longer than 31 characters, and cannot contain Firebase-forbidden key characters. Check `lastSensorRegistrationSucceeded()` after an `.add()` call to detect rejected registrations.

## Controls

Controls are values written by the SwitchLink app and consumed by the device. They use the **`r_`** prefix.

The intended API uses an explicit value type and a callback that receives the requested value:

```cpp
void onRelayCommand(bool requestedState) {
    // Apply the requested state to the relay hardware.
}

switchlink
    .controls()
    .add<bool>("relay", onRelayCommand);
```

The library listens for `r_relay` and invokes the callback when a new boolean command is received. Receiving a command does not by itself prove that the hardware successfully applied it; application code remains responsible for handling the hardware operation.

## Intended end-to-end API shape

The following combines the implemented sensor-registration API with planned configuration and control APIs. Only the sensor registration calls are currently implemented:

```cpp
#include <SwitchLinkClient.h>

SwitchLinkClient switchlink;

float voltage = 0.0f;

float readCurrent() {
    return getCurrentFromSensor();
}

void onRelayCommand(bool requestedState) {
    digitalWrite(RELAY_PIN, requestedState ? HIGH : LOW);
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
            .add("voltage", voltage) // Publishes as w_voltage
            .add<float>("current", readCurrent) // Publishes as w_current
        .controls()
            .add<bool>("relay", onRelayCommand) // Receives as r_relay
        .connect();
}

void loop() {
    switchlink.loop();
}
```

The builder API is still evolving. Labels and units are local registration metadata unless SwitchLink is confirmed to consume a documented metadata format.

### Current implementation boundary

Implemented: `begin()`, `sensors()`, all three sensor `.add()` forms, fixed-capacity registration, duplicate/invalid-name rejection, generated `w_` Firebase keys, type metadata and reading the current registered value locally.

Not implemented yet: Firebase authentication/connection, RTDB writes, periodic scheduling, controls/`r_` subscriptions, labels/units storage, and AVR bridge support. `connect()` currently performs configuration validation only; it does not open a network connection.

## Native API test

A host-side C++11 test covers variable references, deduced getters, explicitly typed getters, live variable reads, generated Firebase keys, duplicate/invalid-name rejection and the fixed sensor limit. Build it from the repository root with:

```sh
g++ -std=c++11 -Wall -Wextra -pedantic -Isrc src/SwitchLinkClient.cpp test/native/test_sensor_registration.cpp -o sensor_test
./sensor_test
```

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
