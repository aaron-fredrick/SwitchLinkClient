# ESP32 GPIO13, switch timestamp and SwitchLink control test (PlatformIO)

This example tests four falling-edge switch inputs, four timestamp telemetry sensors, and one Firebase-controlled LED. Polling and SSE use separate source files and PlatformIO environments.

## Running PlatformIO

Use the included `pio.ps1` wrapper:

```powershell
& ".\pio.ps1" run -e esp32dev_led_pretest
& ".\pio.ps1" run -e esp32dev
& ".\pio.ps1" run -e esp32dev_sse
```

Or run from the repository root:

```powershell
pio -d examples/ESP32/FirebaseTelemetryAndControls run -e esp32dev
```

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

`main_polling.cpp` uses periodic Firebase control polling:

```powershell
& ".\pio.ps1" run -e esp32dev
& ".\pio.ps1" run -e esp32dev -t upload
& ".\pio.ps1" device monitor -b 115200
```

## SSE example

`main_sse.cpp` defines `SWITCHLINK_USE_SSE` in the source file and uses a dedicated TLS stream client:

```powershell
& ".\pio.ps1" run -e esp32dev_sse
& ".\pio.ps1" run -e esp32dev_sse -t upload
& ".\pio.ps1" device monitor -b 115200
```

Both applications register the same boolean callback control, `r_led`. Change it under `/devicePowerMonitor/data` to JSON boolean `true` or `false` to drive GPIO13 HIGH or LOW. The callback prints `[CONTROL] led: ON/OFF` when the value changes.

Both modes publish `w_sw1` through `w_sw4` on switch presses. Sensor publishing is independent of the control transport.

## GPIO LED pre-test

Connect an LED with a suitable series resistor to GPIO13 and GND, or use the board LED only if it is wired to GPIO13.

```powershell
& ".\pio.ps1" run -e esp32dev_led_pretest
& ".\pio.ps1" run -e esp32dev_led_pretest -t upload
& ".\pio.ps1" device monitor -b 115200
```

The pre-test compiles only `src/pretest_led.cpp`. Default board is ESP32 Dev Module; monitor speed is 115200 baud. `setInsecure()` is for development only; configure TLS certificate validation for production.
