# ESP32 GPIO13 / SwitchLink control test (PlatformIO)

This project has three separate build environments. Run the GPIO pre-test first
to verify the LED and wiring independently of Wi-Fi and Firebase. Then build the polling or SSE firmware to verify the SwitchLink boolean control.

## Running PlatformIO from any directory

Use the included `pio.ps1` wrapper. It sets the PlatformIO project directory
to this example's location, so the current PowerShell working directory does
not matter:

```powershell
& "C:\path\to\SwitchLinkClient\examples\ESP32\FirebaseTelemetryAndControls\pio.ps1" run -e esp32dev_led_pretest
& "C:\path\to\SwitchLinkClient\examples\ESP32\FirebaseTelemetryAndControls\pio.ps1" run -e esp32dev
```

You can also run PlatformIO directly from the repository root:

```powershell
pio -d examples/ESP32/FirebaseTelemetryAndControls run -e esp32dev
```

## 1. GPIO pre-test (no Firebase)

Connect the LED (with a suitable series resistor) to GPIO13 and GND, or use
the board's LED only if it is actually wired to GPIO13.

```powershell
& ".\pio.ps1" run -e esp32dev_led_pretest
& ".\pio.ps1" run -e esp32dev_led_pretest -t upload
& ".\pio.ps1" device monitor -b 115200
```

The LED should blink at 500 ms intervals. This environment compiles only
`src/pretest_led.cpp`; it does not compile or run the Firebase application.

## 2. Firebase control test

1. Copy `include/secrets.h.example` to `include/secrets.h`.
2. Fill in Wi-Fi credentials, Firebase Web API key, RTDB URL and the device
   account's Email/Password credentials.
3. Enable Email/Password authentication in Firebase Authentication and set
   RTDB rules to permit the device account to read its device data.
4. Build and upload the main environment:

```powershell
& ".\pio.ps1" run -e esp32dev
& ".\pio.ps1" run -e esp32dev -t upload
& ".\pio.ps1" device monitor -b 115200
```

The firmware registers one boolean callback control named `led`. On first
Firebase connection, SwitchLinkClient checks `/devicePowerMonitor/data/r_led`.
If it is missing, the library creates it with the Boolean default `false`.
If it already exists, its value is preserved and applied.

After the device connects, change `r_led` in the SwitchLink app or Firebase
Realtime Database to JSON boolean `true` to drive GPIO13 HIGH, or `false`
to drive it LOW. Do not enter the strings `"true"` or `"false"`; they must
be JSON booleans. You do not need to create the JSON path manually.

The firmware calls `switchlink.loop()` continuously. Both modes publish sensors and initialise missing controls through the normal request client. Polling mode reads controls periodically. SSE mode subscribes to `/devicePowerMonitor/data` using the separate stream client and receives leaf `r_` control updates. Serial output reports `[CONTROL] led: ON/OFF` when the callback runs.

## Transport modes\n\n- `esp32dev`: normal periodic control polling.\n- `esp32dev_sse`: Firebase RTDB Server-Sent Events using a dedicated TLS client. The `.streamClient(...)` object must outlive `SwitchLinkClient`.\n- If `.streamClient(...)` is omitted, the backend remains in polling mode.\n- SSE currently dispatches leaf control events (`/r_name`). Root-level JSON patch payloads are ignored; polling mode remains the compatibility fallback for those updates.\n\n## Notes

- Default board: ESP32 Dev Module (`esp32dev`), monitor: 115200 baud.
- SwitchLinkClient is linked from the repository root using PlatformIO's
  local-folder symbolic-link dependency. FirebaseClient 2.2.13 is declared
  in the library manifest and resolved as a transitive dependency.
- The pre-test deliberately has no Firebase dependency.
- On Windows, symbolic-link creation may require Windows Developer Mode or
  an elevated terminal, depending on local security policy.
- `setInsecure()` is for initial development only; configure TLS certificate
  validation before production use.
