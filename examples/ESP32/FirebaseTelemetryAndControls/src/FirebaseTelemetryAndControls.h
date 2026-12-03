#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <SwitchLinkClient.h>
#include <time.h>
#include <string.h>
#include "secrets.h"

static const uint8_t LED_PIN = 13;
static const uint8_t SWITCH_PINS[4] = {34, 35, 39, 36};
static const uint32_t SWITCH_DEBOUNCE_MS = 35;

WiFiClientSecure firebaseNetworkClient;
#ifdef SWITCHLINK_USE_SSE
WiFiClientSecure firebaseStreamClient;
#endif
SwitchLinkClient switchlink;

bool reportedReady = false;
char lastPrintedError[128] = {0};

volatile bool switchPending[4] = {false, false, false, false};
volatile uint32_t switchEdgeAt[4] = {0, 0, 0, 0};

void IRAM_ATTR onS1Falling() { switchEdgeAt[0] = millis(); switchPending[0] = true; }
void IRAM_ATTR onS2Falling() { switchEdgeAt[1] = millis(); switchPending[1] = true; }
void IRAM_ATTR onS3Falling() { switchEdgeAt[2] = millis(); switchPending[2] = true; }
void IRAM_ATTR onS4Falling() { switchEdgeAt[3] = millis(); switchPending[3] = true; }

typedef void (*SwitchIsr)();
static SwitchIsr const SWITCH_ISRS[4] = {
    onS1Falling, onS2Falling, onS3Falling, onS4Falling
};

void registerSwitchSensors() {
    switchlink.sensors()
        .add<uint32_t>("sw1", nullptr)
        .add<uint32_t>("sw2", nullptr)
        .add<uint32_t>("sw3", nullptr)
        .add<uint32_t>("sw4", nullptr);
}

void registerSwitchInputs() {
    for (uint8_t i = 0; i < 4; ++i) {
        // GPIO34/35/39/36 have no internal pull resistors. Each switch needs
        // an external pull-up to 3.3 V and connects its GPIO to GND when pressed.
        pinMode(SWITCH_PINS[i], INPUT);
        attachInterrupt(digitalPinToInterrupt(SWITCH_PINS[i]), SWITCH_ISRS[i], FALLING);
    }
}

void publishSwitchTimestamp(uint8_t index) {
    const time_t now = time(nullptr);
    if (now < 1700000000) {
        Serial.println("[SWITCH] Ignored press: Colombo time has not synchronised yet");
        return;
    }

    const char* names[4] = {"sw1", "sw2", "sw3", "sw4"};
    const uint32_t unixTimestamp = static_cast<uint32_t>(now);
    if (!switchlink.setSensorValue<uint32_t>(names[index], unixTimestamp)) {
        Serial.print("[SWITCH] Failed to update sensor ");
        Serial.println(names[index]);
        return;
    }

    struct tm localTime;
    if (getLocalTime(&localTime, 0)) {
        char timestampText[24];
        strftime(timestampText, sizeof(timestampText), "%Y-%m-%d %H:%M:%S", &localTime);
        Serial.print("[SWITCH] ");
        Serial.print(names[index]);
        Serial.print(" falling edge at ");
        Serial.print(timestampText);
        Serial.println(" (Asia/Colombo)");
    } else {
        Serial.print("[SWITCH] ");
        Serial.print(names[index]);
        Serial.print(" falling edge; Unix timestamp: ");
        Serial.println(static_cast<unsigned long>(unixTimestamp));
    }
}

void processSwitchEvents() {
    const uint32_t now = millis();

    for (uint8_t i = 0; i < 4; ++i) {
        bool pending;
        uint32_t edgeAt;

        noInterrupts();
        pending = switchPending[i];
        edgeAt = switchEdgeAt[i];
        interrupts();

        if (!pending || static_cast<uint32_t>(now - edgeAt) < SWITCH_DEBOUNCE_MS) {
            continue;
        }

        noInterrupts();
        const bool unchangedEdge = switchPending[i] && switchEdgeAt[i] == edgeAt;
        if (unchangedEdge) switchPending[i] = false;
        interrupts();

        if (!unchangedEdge || digitalRead(SWITCH_PINS[i]) != LOW) continue;
        publishSwitchTimestamp(i);
    }
}

void setup() {
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LOW);

    registerSwitchSensors();
    registerSwitchInputs();

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("Connecting to Wi-Fi");
    while (WiFi.status() != WL_CONNECTED) {
        delay(250);
        Serial.print('.');
    }
    Serial.println();
    Serial.println("Wi-Fi connected");

    // Colombo is UTC+05:30. Unix timestamps remain timezone-independent UTC epoch values.
    configTzTime("Asia/Colombo", "pool.ntp.org", "time.google.com");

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

    switchlink.controls().add<bool>("led", [](bool enabled) {
        digitalWrite(LED_PIN, enabled ? HIGH : LOW);
        Serial.print("[CONTROL] led: ");
        Serial.println(enabled ? "ON" : "OFF");
    });

    if (!switchlink.connect()) {
        Serial.println("SwitchLink backend failed to start. Check configuration.");
    } else {
        Serial.println("Firebase authentication starting...");
#ifdef SWITCHLINK_USE_SSE
        Serial.println("Control transport: Firebase RTDB SSE");
#else
        Serial.println("Control transport: periodic polling");
#endif
    }
}

void loop() {
    switchlink.loop();
    processSwitchEvents();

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
