#include <Arduino.h>

// Standalone GPIO check. This file is selected only by env:esp32dev_led_pretest.
static const uint8_t LED_PIN = 13;

void setup() {
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
}

void loop() {
    digitalWrite(LED_PIN, HIGH);
    delay(500);
    digitalWrite(LED_PIN, LOW);
    delay(500);
}
