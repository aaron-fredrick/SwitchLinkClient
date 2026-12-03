# ESP32 GPIO13 / SwitchLink control test (PlatformIO)

This project has two separate build environments. Run the GPIO pre-test first
to verify the LED and wiring independently of Wi-Fi and Firebase. Then build
the main firmware to verify the SwitchLink boolean control.

## 1. GPIO pre-test (no Firebase)

Connect the LED (with a suitable series resistor) to GPIO13 and GND, or use
the board's LED only if it is actually wired to GPIO13.

```sh
pio run -e esp32dev_led_pretest
pio run -e esp32dev_led_pretest -t upload
pio device monitor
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

```sh
pio run -e esp32dev
pio run -e esp32dev -t upload
pio device monitor
```

The firmware registers one boolean callback control named `led`. On first
Firebase connection, SwitchLinkClient checks `/devicePowerMonitor/data/r_led`.
If it is missing, the library creates it with the Boolean default `false`.
If it already exists, its value is preserved and applied.

After the device connects, change `r_led` in the SwitchLink app or Firebase
Realtime Database to JSON boolean `true` to drive GPIO13 HIGH, or `false` to
drive it LOW. Do not enter the strings `"true"` or `"false"`; they must be
JSON booleans. You do not need to create the JSON path manually.

The main firmware calls `switchlink.loop()` continuously to service Firebase
authentication and control polling. Serial output reports authentication and
Firebase errors.

## Notes

- Default board: ESP32 Dev Module (`esp32dev`), monitor: 115200 baud.
- The main environment resolves SwitchLinkClient from the repository root and
  pins Mobizt FirebaseClient to 2.2.13.
- The pre-test deliberately has no Firebase dependency.
- `setInsecure()` is for initial development only; configure TLS certificate
  validation before production use.
