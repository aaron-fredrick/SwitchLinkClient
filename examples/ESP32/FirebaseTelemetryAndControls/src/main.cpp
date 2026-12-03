#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <SwitchLinkClient.h>
#include <string.h>
#include "secrets.h"

static const uint8_t LED_PIN = 13;

WiFiClientSecure firebaseNetworkClient;
#ifdef SWITCHLINK_USE_SSE
WiFiClientSecure firebaseStreamClient;
#endif
SwitchLinkClient switchlink;

bool reportedReady = false;
char lastPrintedError[128] = { 0 };

void setup() {
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LOW);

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
#ifdef SWITCHLINK_USE_SSE
    firebaseStreamClient.setInsecure();
#endif

    switchlink.begin("devicePowerMonitor");
    switchlink.firebase()
        .apiKey(FIREBASE_API_KEY)
        .databaseUrl(FIREBASE_DATABASE_URL)
        .email(FIREBASE_DEVICE_EMAIL)
        .password(FIREBASE_DEVICE_PASSWORD)
        .client(firebaseNetworkClient)
#ifdef SWITCHLINK_USE_SSE
        .streamClient(firebaseStreamClient)
#endif
        ;

    // Firebase: /devicePowerMonitor/data/r_led
    // Set this value to true or false in the SwitchLink app / RTDB.
    switchlink.controls().add<bool>("led", [](bool enabled) {
        digitalWrite(LED_PIN, enabled ? HIGH : LOW);
        Serial.print("[CONTROL] led: ");
        Serial.println(enabled ? "ON" : "OFF");
    });

    if (!switchlink.connect()) {
        Serial.println("SwitchLink backend failed to start. Check configuration.");
    } else {
        Serial.println("Firebase authentication starting...");
    }
}

void loop() {
    // Services Firebase authentication, telemetry and the selected control transport.
    switchlink.loop();

    if (switchlink.isConnected() && !reportedReady) {
        reportedReady = true;
        Serial.println("Firebase authenticated; waiting for r_led");
    }

    const char* error = switchlink.firebaseError();
    if (error && error[0] != '\0' && strcmp(error, lastPrintedError) != 0) {
        strncpy(lastPrintedError, error, sizeof(lastPrintedError) - 1);
        lastPrintedError[sizeof(lastPrintedError) - 1] = '\0';
        Serial.print("Firebase: ");
        Serial.println(error);
    }
}
