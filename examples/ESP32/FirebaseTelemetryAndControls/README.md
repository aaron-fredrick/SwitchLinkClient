# ESP32 switch timestamp and SwitchLink control example

This PlatformIO example registers four switch-timestamp sensors and two Firebase boolean controls (the GPIO13 LED and GPIO25 relay). Polling and SSE use the same application source; the PlatformIO environment selects the control transport.

## Source organisation

- `src/FirebaseTelemetryAndControls.h`: application entry-point declarations only.
- `src/FirebaseTelemetryAndControls.cpp`: application implementation, GPIO/ISR handling, FreeRTOS task, sensor/control registration and Firebase setup.
- `src/main.cpp`: Arduino `setup()` and `loop()` forwarding to the application.
- `src/pretest_led.cpp`: standalone GPIO13 LED pre-test, selected only by its dedicated environment.

The application implementation and global objects are kept in the `.cpp` file, not defined in the public header.

## Running PlatformIO

Use the included `pio.ps1` wrapper:

```powershell
& ".\pio.ps1" run -e esp32dev_led_pretest
& ".\pio.ps1" run -e esp32dev
& ".\pio.ps1" run -e esp32dev_sse
```

Run these commands from this example directory:

```powershell
pio run -e esp32dev
pio run -e esp32dev -t upload
pio device monitor -b 115200
```

If starting at the repository root, first change into `examples/ESP32/FirebaseTelemetryAndControls`.

## Switch wiring

| Switch | ESP32 GPIO | ESP32 pin name | Telemetry key |
|---|---:|---|---|
| S1 | GPIO34 | ADC1_CH6 | `w_sw1` |
| S2 | GPIO35 | ADC1_CH7 | `w_sw2` |
| S3 | GPIO39 | SENSOR_VN | `w_sw3` |
| S4 | GPIO36 | SENSOR_VP | `w_sw4` |

GPIO34, GPIO35, GPIO39 and GPIO36 are input-only and have no internal pull-up or pull-down resistors. For each switch, install an external 10 kΩ pull-up from the GPIO to 3.3 V and connect the switch between the GPIO and GND. Idle is HIGH; pressing pulls LOW and produces a FALLING edge. Do not apply 5 V to these pins.

The firmware uses falling-edge GPIO interrupts. The switches are assumed to have hardware debouncing, so no software debounce is applied. Each minimal IRAM ISR notifies one dedicated FreeRTOS task using an ISR-safe task notification. The task formats the press time as local `YYYY-MM-DD HH:MM:SS.mmm` text and updates the corresponding SwitchLink string sensor:

- S1 → `w_sw1`
- S2 → `w_sw2`
- S3 → `w_sw3`
- S4 → `w_sw4`

Each sensor contains a readable local timestamp string, for example `2026-12-04 01:50:32.427`. The ESP32 clock is configured for `Asia/Colombo` (UTC+05:30). NTP synchronisation is required before a press can be timestamped. SwitchLinkClient string telemetry currently supports manually updated strings up to 63 characters.

## Firebase setup

1. Copy `include/secrets.h.example` to `include/secrets.h`.
2. Fill in Wi-Fi credentials, Firebase Web API key, RTDB URL and the device account's Email/Password credentials.
3. Enable Email/Password authentication and configure RTDB rules to allow the device account to read and write its device data.

## Polling example

The default `esp32dev` environment uses periodic Firebase control polling:

```powershell
& ".\pio.ps1" run -e esp32dev
& ".\pio.ps1" run -e esp32dev -t upload
& ".\pio.ps1" device monitor -b 115200
```

## SSE example

The `esp32dev_sse` environment defines `SWITCHLINK_USE_SSE` through PlatformIO build flags and uses a dedicated TLS stream client:

```powershell
& ".\pio.ps1" run -e esp32dev_sse
& ".\pio.ps1" run -e esp32dev_sse -t upload
& ".\pio.ps1" device monitor -b 115200
```

Both transport modes register these controls under `/devicePowerMonitor/data`:

| Firebase key | Type | GPIO | Behaviour |
|---|---|---:|---|
| `r_led` | Boolean | 13 | `true` drives HIGH; `false` drives LOW |
| `r_relay` | Boolean | 25 | Active-low relay: `true` drives LOW (energised); `false` drives HIGH (de-energised) |

The relay output is initialised HIGH during startup so it begins de-energised. The application also publishes `w_sw1` through `w_sw4` when the corresponding switches are pressed. Sensor publishing is independent of the control transport.

## GPIO LED pre-test

Connect an LED with a suitable series resistor to GPIO13 and GND, or use the board LED only if it is wired to GPIO13.

```powershell
& ".\pio.ps1" run -e esp32dev_led_pretest
& ".\pio.ps1" run -e esp32dev_led_pretest -t upload
& ".\pio.ps1" device monitor -b 115200
```

The pre-test compiles only `src/pretest_led.cpp`. Default board is ESP32 Dev Module; monitor speed is 115200 baud. `setInsecure()` is for development only; configure TLS certificate validation for production.
