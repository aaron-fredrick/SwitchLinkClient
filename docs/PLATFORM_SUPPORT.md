# Platform Support

This is the intended support boundary, not a claim that every board has been tested.

| Platform family | FirebaseClient 2.x | SwitchLinkClient status |
|---|---|---|
| ESP32 | Supported | Primary target |
| ESP8266 | Supported | Target; RAM/TLS limits apply |
| STM32 Arduino cores | 32-bit MCUs are in scope; network + TLS client required | Target; board validation required |
| SAMD / other supported 32-bit MCUs | Supported where network + TLS client exists | Candidate target |
| RP2040 / RP2350 Arduino-Pico | Supported setup documented by FirebaseClient | Candidate target |
| AVR ATmega328P / ATmega2560 | Explicitly excluded | No native backend |

## AVR compatibility plan

Classic AVR boards cannot run the native FirebaseClient 2.x backend. A future bridge backend can preserve the same high-level API while delegating HTTPS/Firebase operations to an ESP32-class network coprocessor.

Until that bridge is implemented and tested, AVR boards are unsupported by the native backend. Adding `avr` to library metadata is not sufficient.

## Network requirements

FirebaseClient 2.x is network-independent. The application supplies a compatible network/TLS client. The Arduino core, network interface, TLS implementation, RAM, and certificate handling determine whether a specific board is viable.

## Validation policy

A platform is marked tested only after compiling and running an example on physical hardware. Compilation alone does not verify authentication, RTDB writes, SSE delivery, reconnect behavior, or TLS stability.
