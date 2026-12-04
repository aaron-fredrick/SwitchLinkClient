# SwitchLinkClient

An open-source C++ client library for connecting embedded devices to the ThingsInNet SwitchLink mobile application through Firebase Realtime Database.

**Author and maintainer:** Aaron Fredrick  
**Organisation:** Green Stream

> **Status:** Firebase email/password authentication and Realtime Database sensor publishing/control polling are implemented for Arduino targets using Mobizt FirebaseClient 2.2.13. Hardware and board combinations still require target-specific testing.

## Goals

- Provide a fluent, builder-style API for registering device telemetry and controls.
- Follow the SwitchLink Firebase Realtime Database naming convention.
- Use the same Firebase library referenced by the SwitchLink tutorial: [Mobizt FirebaseClient](https://github.com/mobizt/FirebaseClient).
- Support Arduino IDE and PlatformIO from one shared source tree.
- Keep application code independent of Firebase-specific implementation details.
- Support ESP32, ESP8266, STM32 and other compatible 32-bit Arduino targets where the underlying network and TLS stack are supported.

## Supported platforms

SwitchLinkClient's supported-platform scope follows the upstream **Mobizt FirebaseClient 2.x** platform support. We are not claiming support for platforms that FirebaseClient does not support.

The current FirebaseClient documentation states that it supports **ESP8266, ESP32 and 32-bit MCUs, except Atmel AVR**. Its published Arduino and PlatformIO metadata lists these platform families:

- ESP32 and ESP8266
- Atmel SAM / SAMD
- STM32
- Teensy
- RP2040
- Arduino GIGA and Portenta
- Arduino Opta
- Renesas UNO

A compatible MCU alone is not sufficient: each board must also have a supported Arduino core and a compatible network and TLS client. Actual SwitchLinkClient support will be confirmed by compiling and testing the relevant board/backend combination.

**Not supported through this FirebaseClient 2.x backend:** Atmel AVR boards, including classic Arduino Uno, Mega and Nano. We will not advertise AVR support unless a separate backend is implemented and tested.

References: FirebaseClient [supported devices](https://github.com/mobizt/FirebaseClient#supported-devices), [Arduino library metadata](https://github.com/mobizt/FirebaseClient/blob/main/library.properties), and [PlatformIO metadata](https://github.com/mobizt/FirebaseClient/blob/main/library.json).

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

## Firebase configuration

Configure the Firebase Realtime Database project using the chainable builder:

```cpp
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <SwitchLinkClient.h>
#include "secrets.h"

WiFiClientSecure networkClient;
SwitchLinkClient switchlink;
float voltage = 230.0f;
bool relayState = false;

void setup() {
    Serial.begin(115200);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) delay(250);

    networkClient.setInsecure(); // Development only; configure certificate validation in production.

    switchlink.begin("devicePowerMonitor")
        .firebase()
        .apiKey(FIREBASE_API_KEY)
        .databaseUrl(FIREBASE_DATABASE_URL)
        .email(FIREBASE_DEVICE_EMAIL)
        .password(FIREBASE_DEVICE_PASSWORD)
        .client(networkClient);

    switchlink.sensors().add("voltage", voltage);
    switchlink.controls().add("relay", relayState);

    if (!switchlink.connect()) {
        Serial.println("SwitchLink configuration/backend start failed");
    }
}

void loop() {
    switchlink.loop();
    if (!switchlink.isConnected() && switchlink.firebaseError()[0] != '\0') {
        Serial.println(switchlink.firebaseError());
    }
}
```

The builder copies credentials into fixed-size internal buffers; it does not retain the caller's string pointers. The network client is non-owning and must remain alive for the lifetime of the SwitchLink client. Configure TLS on that client before passing it to the builder.

Credential capacity limits (including the terminating null byte) are 128 bytes for API key, email and password, and 256 bytes for database URL. Values that are empty or exceed their capacity are rejected; values are not silently truncated. Check `lastFirebaseConfigurationSucceeded()` after a setter, or `firebaseConfigurationComplete()` after all settings are supplied.

**Runtime behavior:** `connect()` starts Firebase email/password authentication asynchronously. It returns `true` when the backend was started, not when sign-in has completed. Call `switchlink.loop()` frequently (ideally on every Arduino loop iteration). Use `switchlink.isConnected()` to check whether Firebase authentication is ready.

- On the first authenticated update cycle, sensors are written to `/<device-name>/data/w_<name>` and controls are checked at `/<device-name>/data/r_<name>`.
- A missing sensor path is created by the first sensor write. A missing control path is created with its registered initial value; existing control values are read and preserved.
- Control values are dispatched through the existing registry: variables are updated, callbacks are invoked, and `nullptr` registrations store the latest value for `getControlValue()`.
- Requests are asynchronous and the runtime does not call `delay()` or block while waiting for Firebase. The backend is allocated once on the heap during `connect()`, and FirebaseClient uses internal dynamic task storage; this is not a zero-heap implementation.
- Boolean values must arrive as JSON booleans. Integer controls require JSON integers and are range-checked. Floating-point controls accept JSON numeric values. Strings, arrays, objects, nulls and out-of-range values are ignored.
- A manually registered sensor (`add<T>(name, nullptr)`) starts at the type default and is published as `0`/`false` without requiring an initial `setSensorValue()` call.
- Control defaults are taken from the registered variable's value at registration, or are value-initialised for callback and manual registrations (`false`, integer `0`, floating-point `0`). Existing Firebase control values always take precedence.
- Arithmetic sensor values remain supported. String telemetry is supported for manually updated sensors through `addString()` and `setSensorStringValue()`, with a fixed 63-character payload limit. `char` remains an 8-bit numeric value.
- This initial backend uses periodic control polling rather than SSE. A caller-owned Arduino `Client` (normally a TLS client such as `WiFiClientSecure`) is used for all requests.

The native host test build uses a backend stub so it can test the portable registration API without Arduino or FirebaseClient. Actual Firebase transport must be built in an Arduino environment and tested against a configured Firebase project.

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

### 4. Register a manually updated sensor

Register the type without supplying a variable or getter:

```cpp
switchlink.sensors().add<float>("ambient", nullptr);
```

Update the value when the application has a new reading:

```cpp
switchlink.setSensorValue("ambient", readTemperature());
```

The sensor is registered with its `w_ambient` key and explicit `float` type. It starts at `0.0f` and is eligible for publication immediately; later calls to `setSensorValue()` replace that value. The source type is deduced automatically. Compatible numeric values are converted to the registered type; floating-point-to-integer, boolean-to-numeric, and out-of-range conversions are rejected.

Read a registered arithmetic sensor by its semantic name when application logic needs the current value:

```cpp
float ambient = switchlink._getSensorValueLocal("ambient");
// Or validate the expected type explicitly:
SwitchLinkSensorValue ambientValue = switchlink._getSensorValueLocal<float>("ambient");
if (ambientValue.isValid()) {
    ambient = ambientValue;
}
```

This reads the live registered variable, invokes its getter, or returns its manually stored value. String sensors use the buffer overload `_getSensorValueLocal(name, buffer, capacity)` (or `readSensorString()` by registry index).

### Sensor registration summary

| Form | What is passed | How the current value is obtained |
|---|---|---|
| `.add("voltage", voltage)` | Variable | Read from the registered variable |
| `.add("voltage", getter)` | Getter callable | Invoke getter; deduce return type |
| `.add<float>("voltage", getter)` | Typed getter callable | Invoke getter; use explicit `float` type |
| `.add<float>("ambient", nullptr)` | Type only | Set later with `setSensorValue("ambient", value)` |

All four forms represent the same SwitchLink telemetry direction. For example, the semantic name `voltage` is published as **`w_voltage`**. The template argument describes the value type; it does not select the SwitchLink prefix.

Registration and publication are separate operations: adding a sensor registers it with the client. The client publishes its initial/current value on its first authenticated update cycle; registration itself does not synchronously trigger a Firebase write. Registration uses a fixed capacity of 16 sensors per client to avoid dynamic allocation. Names must be unique, non-empty, no longer than 31 characters, and cannot contain Firebase-forbidden key characters. Check `lastSensorRegistrationSucceeded()` after an `.add()` call to detect rejected registrations.

## Local value accessors

`_getSensorValueLocal(name)` reads arithmetic sensors synchronously and returns a typed value proxy. For string sensors, use the same method name with a caller-owned output buffer: `_getSensorValueLocal(name, buffer, capacity)`. `_setControlValueLocal(name, value)` applies a device-local control update through its registered variable, callback, or manual storage; it does not write to Firebase.

Remote operations are explicitly asynchronous and require an authenticated Firebase backend. `_getSensorValueRemote(name, callback)` reads `w_<name>` and invokes a `void callback(const SwitchLinkRemoteValue&)` function from `switchlink.loop()`. The result exposes `success`, `type`, `value` for arithmetic data, and `text` for string data. `_setControlValueRemote(name, value)` writes the typed value to `r_<name>`; the normal control polling/SSE path subsequently dispatches it to the registered local control. Remote writes do not directly invoke the local callback, preventing duplicate dispatch. One explicit remote operation may be in flight at a time; a call made while that slot is occupied returns `false`. The native backend stub rejects remote requests.



Example remote read callback:

```cpp
void onRemoteStatus(const SwitchLinkRemoteValue& result) {
    if (!result.success) {
        Serial.println("Remote sensor read failed");
        return;
    }
    if (result.isString()) Serial.println(result.text);
    else if (result.type == SwitchLinkValueType::Float) Serial.println(result.value.floatValue);
}

// Call after isConnected() becomes true:
switchlink._getSensorValueRemote("status", onRemoteStatus);
switchlink._setControlValueRemote("relay", true);
```

## Controls

Controls are values written by the SwitchLink app and consumed by the device. They use the **`r_`** prefix. The control builder supports variable-based and callback-based registration.

### 1. Register a variable

Declare an ordinary application variable and pass it by non-const reference:

```cpp
bool relayState = false;
int motorSpeed = 0;

switchlink.controls()
    .add("relay", relayState)
    .add("motorSpeed", motorSpeed);
```

- The compiler deduces the variable type.
- When the backend receives a Firebase update, it writes the decoded value into the registered variable.
- The variable must remain alive and writable for the lifetime of its registration.
- Temporary and const variables are not supported.

### 2. Register a callback

Specify the control value type explicitly. This is intentional: C++11 cannot portably deduce a lambda's parameter type.

```cpp
int relayPin = 25;

switchlink.controls().add<bool>(
    "relay",
    [relayPin](bool state) {
        digitalWrite(relayPin, state ? HIGH : LOW);
    }
);
```

The callback receives exactly one argument: the value decoded from Firebase. Use the lambda capture list for additional application context; captured values are local to the device and are not sent through Firebase.

Callbacks must return `void`, be trivially copyable and trivially destructible, and fit within the 32-byte inline storage. This supports function pointers and typical small capturing lambdas without dynamic allocation. The Firebase polling backend retrieves values asynchronously and dispatches callbacks from `loop()`, rather than invoking application code from a network event callback.

### Device-local control updates

Controls are normally updated by the app through Firebase. A physical button, local automation rule, or safety interlock may also need to change a registered control from firmware. Use `_setControlValueLocal()`:

```cpp
switchlink._setControlValueLocal("relay", true);
```

This performs the same registered dispatch as an incoming control update: it writes the registered variable, invokes the callback, or updates the manually stored value. The value must be compatible with the registered type; unsafe conversions and unknown names are rejected. This is a **local device update only**: it does not write to Firebase or change the app-to-device `r_` direction.

### 3. Register a manually retrieved control

A control can be registered with its type but without a variable or callback:

```cpp
switchlink.controls().add<bool>("remoteRelay", nullptr);
```

When the backend delivers a control update, the client stores the latest value. Retrieve it from application code:

```cpp
SwitchLinkControlValue relayCommand = switchlink.getControlValue("remoteRelay");

if (relayCommand.isValid()) {
    digitalWrite(RELAY_PIN, static_cast<bool>(relayCommand) ? HIGH : LOW);
}
```

`getControlValue(name)` returns a lightweight value proxy whose type comes from the registered control. The caller does not repeat `<T>` or pass an output variable:

```cpp
bool relayCommand = switchlink.getControlValue("remoteRelay");
```

You can also specify the expected type explicitly:

```cpp
SwitchLinkControlValue relayCommand = switchlink.getControlValue<bool>("remoteRelay");
```

With `<T>`, the library checks that the requested type matches the type established during registration. A mismatch produces an invalid proxy. Without `<T>`, the proxy's conversion is inferred from the destination variable. In both forms, check `isValid()` before using the value; an invalid proxy converts to a value-initialized result such as `false` or `0`. The Firebase backend polls the registered `r_` keys automatically while `loop()` is serviced. The control API itself remains independent of Firebase.

### Control dispatch boundary

`applyControlValue(index, value)` is the local dispatch entry point intended for the Firebase backend. It updates the registered variable, invokes its callback, or stores the value for a manually retrieved control. It does not connect to Firebase, subscribe to `r_` keys, or decode RTDB JSON.

Each client supports up to 16 controls. Names follow Firebase key restrictions, and the library generates `r_<name>` automatically. Check `lastControlRegistrationSucceeded()` after registration to detect a rejected control.

## Example application

A complete ESP32 example is available at [`examples/ESP32/FirebaseTelemetryAndControls/FirebaseTelemetryAndControls.ino`](examples/ESP32/FirebaseTelemetryAndControls/FirebaseTelemetryAndControls.ino).

The same example is available as a standalone **PlatformIO project** in
[`examples/ESP32/FirebaseTelemetryAndControls/`](examples/ESP32/FirebaseTelemetryAndControls/).
Open that directory in VS Code with the PlatformIO extension, copy
`include/secrets.h.example` to `include/secrets.h`, fill in credentials, then run:

```sh
pio run
pio run -t upload
pio device monitor
```

The PlatformIO project uses the local repository as its SwitchLinkClient
dependency and pins Mobizt FirebaseClient to 2.2.13. Its complete setup
instructions are in the example's [README](examples/ESP32/FirebaseTelemetryAndControls/README.md).
 It demonstrates:

- Sensor variable, getter and manual-value registration.
- Control variable, callback and manually retrieved control registration.
- Wi-Fi/TLS setup, Firebase email/password configuration and asynchronous `connect()`.
- Error reporting through `firebaseError()` and runtime servicing through `loop()`.

Copy the adjacent `secrets.h.example` to `secrets.h` and fill in your credentials before compiling the example.

### Current implementation boundary

Implemented: Firebase email/password authentication, token servicing, asynchronous RTDB sensor writes, missing-path initialisation for registered sensors and controls, asynchronous control polling and dispatch, sensor variable/getter/manual registration and name-based reads, control variable/callback/manual registration and device-local updates, inferred and range-checked numeric conversions, manual control value reads, fixed-capacity registries, duplicate/invalid-name rejection, generated `w_` and `r_` keys, and native registry tests.

Not implemented: SSE-based control subscriptions, labels/units metadata exchange, and an AVR bridge backend. The current backend uses asynchronous 1-second polling for controls.
## Native API test

A host-side C++11 test covers sensor variable/getter/manual registration and named reads, string sensor reads, control variable/callback/manual registration, captured callback context, inferred manual sensor updates with compatible casts and range rejection, manual control reads and device-local control updates, generated Firebase keys, duplicate/invalid-name rejection and registry limits. Build it from the repository root with:

```sh
g++ -std=c++11 -Wall -Wextra -pedantic -Isrc src/SwitchLinkClient.cpp test/native/test_sensor_registration.cpp -o sensor_test
./sensor_test
```

## Source layout

The public header and implementation live under `src/` because this is an Arduino 1.5-format library. Arduino compiles `src/` recursively and adds that directory to the include path. Keep public headers directly in `src/`; internal headers and template implementation files belong in subdirectories such as `src/detail/`. A separate top-level `include/` directory would require build-system-specific include-path configuration and would not be discovered by the standard Arduino library layout.

```text
SwitchLinkClient/
├── src/
│   ├── SwitchLinkClient.h       # Public API header
│   ├── SwitchLinkClient.cpp     # Non-template implementation
│   └── detail/
│       └── SwitchLinkClient.tpp # Template definitions
├── examples/
├── test/
├── library.json
├── library.properties
└── README.md
```

## Dependencies

- [FirebaseClient by Mobizt](https://github.com/mobizt/FirebaseClient)
- The network/TLS client appropriate for the target board (for example, WiFi on ESP32).

FirebaseClient 2.2.13 is declared as a dependency in `library.json` and `library.properties`. Platform-specific TLS/network clients remain the application’s responsibility.

## Build environments

The library is intended to be installable through:

- Arduino IDE Library Manager / ZIP installation.
- PlatformIO Library Dependency Finder.

The same `src/` implementation will be used by both environments.

## Security

Do not commit Firebase API keys, user passwords, Wi-Fi credentials or private certificates. Examples will use a separate, ignored `secrets.h` file. Enable the Firebase Authentication Email/Password provider and configure Firebase Realtime Database security rules for the device account. Test-mode database rules are not suitable for deployment.

## License

This project is intended to use the MIT License. The copyright holder is deliberately left as a placeholder until ownership is confirmed as either Aaron Fredrick's personal work or company-owned work by Green Stream.

**Before publishing or distributing a release:** replace `[COPYRIGHT HOLDER — CONFIRM OWNERSHIP]` in `LICENSE` with the correct legal copyright holder. Do not treat the placeholder as a final copyright notice.


### String telemetry

Register and update a text sensor using the dedicated string API:

```cpp
char lastPressed[64];
switchlink.sensors().addString("lastPressed");
switchlink.setSensorStringValue("lastPressed", "2026-12-04 01:50:32.427");
switchlink._getSensorValueLocal("lastPressed", lastPressed, sizeof(lastPressed));
```

String sensors are manually updated, support up to 63 characters plus the null terminator, and are published to Firebase as JSON strings. They do not use the arithmetic `SwitchLinkValue` union or numeric conversion API.
