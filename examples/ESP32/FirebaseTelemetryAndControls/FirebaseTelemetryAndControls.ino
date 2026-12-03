#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <SwitchLinkClient.h>
#include "secrets.h"
#include <string.h>

static const uint8_t RELAY_PIN = 25;

WiFiClientSecure firebaseNetworkClient;
SwitchLinkClient switchlink;

float voltage = 230.0f;
bool relayState = false;
bool reportedReady = false;
bool lastManualRelay = false;
bool hasManualRelay = false;
char lastPrintedError[128] = { 0 };
uint32_t lastSampleMs = 0;

void setup() {
    Serial.begin(115200);
    pinMode(RELAY_PIN, OUTPUT);
    digitalWrite(RELAY_PIN, LOW);

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("Connecting to Wi-Fi");
    while (WiFi.status() != WL_CONNECTED) {
        delay(250);
        Serial.print('.');
    }
    Serial.println();
    Serial.println("Wi-Fi connected");

    // Development convenience only. Configure certificate validation for production.
    firebaseNetworkClient.setInsecure();

    switchlink.begin("devicePowerMonitor");

    switchlink.firebase()
        .apiKey(FIREBASE_API_KEY)
        .databaseUrl(FIREBASE_DATABASE_URL)
        .email(FIREBASE_DEVICE_EMAIL)
        .password(FIREBASE_DEVICE_PASSWORD)
        .client(firebaseNetworkClient);

    // Device -> Firebase -> SwitchLink app (w_voltage).
    switchlink.sensors()
        .add("voltage", voltage)
        .add("frequency", []() { return 50.0f; })
        .add<float>("ambient", nullptr);
    switchlink.setSensorValue("ambient", 25.0);

    // SwitchLink app -> Firebase -> device (r_relay).
    switchlink.controls()
        .add("relay", relayState)
        .add<bool>("relayCallback", [](bool enabled) {
            digitalWrite(RELAY_PIN, enabled ? HIGH : LOW);
        })
        .add<bool>("manualRelay", nullptr);

    if (!switchlink.connect()) {
        Serial.println("SwitchLink backend failed to start. Check configuration.");
    } else {
        Serial.println("Firebase authentication starting...");
    }
}

void loop() {
    // Required: services authentication, async requests, sensor writes and control polling.
    switchlink.loop();

    // Simulated telemetry so the example visibly changes in the SwitchLink app.
    const uint32_t now = millis();
    if (static_cast<uint32_t>(now - lastSampleMs) >= 1000) {
        lastSampleMs = now;
        voltage += 0.1f;
        if (voltage > 240.0f) voltage = 230.0f;
    }

    if (switchlink.isConnected() && !reportedReady) {
        reportedReady = true;
        Serial.println("Firebase authenticated; SwitchLink runtime active");
    }

    const char* error = switchlink.firebaseError();
    if (error && error[0] != '\0' && strcmp(error, lastPrintedError) != 0) {
        strncpy(lastPrintedError, error, sizeof(lastPrintedError) - 1);
        lastPrintedError[sizeof(lastPrintedError) - 1] = '\0';
        Serial.print("Firebase: ");
        Serial.println(error);
    }

    SwitchLinkControlValue manualRelay = switchlink.getControlValue("manualRelay");
    if (manualRelay.isValid()) {
        const bool value = static_cast<bool>(manualRelay);
        if (!hasManualRelay || value != lastManualRelay) {
            hasManualRelay = true;
            lastManualRelay = value;
            Serial.print("manualRelay = ");
            Serial.println(value ? "true" : "false");
        }
    }

    // Your application can update sensor variables at any time.
    // The next telemetry cycle publishes the latest value.
}
