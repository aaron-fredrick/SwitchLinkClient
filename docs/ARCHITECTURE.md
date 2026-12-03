# SwitchLinkClient Architecture

## Objective

Provide one C++ API for Arduino IDE and PlatformIO projects that exposes the ThingsInNet SwitchLink data convention while keeping application code independent of FirebaseClient details.

The first backend is Mobizt's `FirebaseClient` 2.x, the same library referenced by the SwitchLink tutorial.

## SwitchLink RTDB contract

Device data is stored below `/<device-name>/data/`.

| Prefix | Direction | Meaning |
|---|---|---|
| `w_` | Device → Firebase → App | Device-published telemetry (read-only in the app) |
| `r_` | App → Firebase → Device | App-written controls (read by the device) |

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

The public API should use semantic names (for example, `voltage` and `relay`). The backend adds the prefix and path. Callers should not construct Firebase paths manually.

SwitchLink allows users to assign display names and units in the app. Do not invent a Firebase metadata schema for labels or units. Keep them as local registration metadata unless an app-readable format is documented.

## API principles

- Fluent builder/configuration API.
- Sensor registrations publish values using the `w_` prefix.
- Control registrations receive values using the `r_` prefix.
- Infer supported scalar types from sensor references.
- Use explicit types for control callbacks where inference is ambiguous.
- Separate sensor and control registration.
- Provide named sensor reads for application logic that needs the currently registered value.
- Permit device-local control updates through the same registered variable/callback/manual dispatch path used by remote commands; local updates do not write to the app-to-device `r_` Firebase path.
- Keep labels/units separate from Firebase keys and JSON types.
- Keep FirebaseClient types out of the public API.
- Cooperative, non-blocking runtime; call `loop()` regularly.
- Reject mismatched control JSON types instead of silently coercing them.
- A delivered command is not proof that hardware applied the requested state.

## Backend boundary

FirebaseClient-specific code belongs behind an internal backend interface. The application supplies a caller-owned Arduino `Client` network/TLS instance through the Firebase builder, following FirebaseClient 2.x's network-independent design. The initial public builder stores API key, database URL, email, password and a non-owning network-client pointer in fixed-capacity storage.

The Arduino backend is implemented with Mobizt FirebaseClient 2.2.13. It creates a `UserAuth` email/password session, services token renewal and async work through `FirebaseApp::loop()`, and uses one caller-owned Arduino `Client` through `AsyncClientClass`.

- Sensors are published asynchronously to `/<device-name>/data/w_<name>`.
- Controls are polled asynchronously from `/<device-name>/data/r_<name>`.
- The default update interval is 1000 ms.
- Incoming values are checked against the registered scalar type and integer range before they reach `applyControlValue()`.
- The backend is created once with a nothrow heap allocation during `connect()`. It uses fixed arrays of `AsyncResult` objects sized to the registry capacities; FirebaseClient itself also uses internal dynamic task storage. This is not a zero-heap implementation.
- `connect()` starts the backend and authentication without blocking. `isConnected()` becomes true when FirebaseClient reports the app ready.
- `firebaseError()` exposes the latest authentication or request error text.

The first backend uses polling rather than SSE. This intentionally avoids requiring a second TLS client and makes the initial integration usable with the single `.client(...)` setting. SSE can be added later as an optimization, without changing the sensor/control registration API.

Native host builds use a stub backend so registry tests do not need Arduino or FirebaseClient headers. A successful native `connect()` test verifies configuration plumbing only; it does not verify Firebase networking.

## Platform strategy

FirebaseClient 2.x supports ESP8266, ESP32 and 32-bit MCUs, excluding Atmel AVR. STM32 use requires a compatible Arduino core, network interface and TLS client.

Classic AVR boards (Uno/Mega/Nano) are not native FirebaseClient 2.x targets. Preserve the public API so a future network-bridge backend can delegate Firebase operations to an ESP-class coprocessor. Do not claim native AVR support until that backend is implemented and tested.

## Packaging

- Arduino IDE: `library.properties`
- PlatformIO: `library.json`
- Shared source: `src/`
- Examples: `examples/`
- Portable tests: `test/`

Both IDEs must compile the same source tree.
