# SwitchLinkClient Architecture

## Objective

Provide one C++ API for Arduino IDE and PlatformIO projects that exposes the ThingsInNet SwitchLink data convention while keeping application code independent of FirebaseClient details.

The first backend is Mobizt's `FirebaseClient` 2.x, the same library referenced by the SwitchLink tutorial.

## SwitchLink RTDB contract

Device data is stored below `/<device-name>/data/`.

| Prefix | Direction | Meaning |
|---|---|---|
| `r_` | Device → Firebase → App | Read-only telemetry |
| `w_` | App → Firebase → Device | Writable controls |

Example:

```json
{
  "devicePowerMonitor": {
    "data": {
      "r_voltage": 230.4,
      "r_current": 2.1,
      "w_relay": true
    }
  }
}
```

The public API should use semantic names (for example, `voltage` and `relay`). The backend adds the prefix and path. Callers should not construct Firebase paths manually.

SwitchLink allows users to assign display names and units in the app. Do not invent a Firebase metadata schema for labels or units. Keep them as local registration metadata unless an app-readable format is documented.

## API principles

- Fluent builder/configuration API.
- Infer supported scalar types from sensor references.
- Use explicit types for control callbacks where inference is ambiguous.
- Separate sensor and control registration.
- Keep labels/units separate from Firebase keys and JSON types.
- Keep FirebaseClient types out of the public API.
- Cooperative, non-blocking runtime; call `loop()` regularly.
- Reject mismatched control JSON types instead of silently coercing them.
- A delivered command is not proof that hardware applied the requested state.

## Backend boundary

FirebaseClient-specific code belongs behind an internal backend interface. The application supplies network/TLS client instances, following FirebaseClient 2.x's network-independent design.

The initial RTDB backend is planned to use `FirebaseApp`, `UserAuth`, `RealtimeDatabase`, a request client, and a dedicated stream client for SSE. A stream rooted at `/<device-name>/data` can dispatch changes to registered `w_` controls, subject to validation against FirebaseClient stream behavior.

Polling may be added as a non-blocking fallback if a target cannot sustain SSE.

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
