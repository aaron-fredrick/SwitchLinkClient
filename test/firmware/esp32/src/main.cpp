#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <SwitchLinkClient.h>

static const char* WIFI_SSID = "compile-test-ssid";
static const char* WIFI_PASSWORD = "compile-test-password";
static const char* FIREBASE_API_KEY = "compile-test-api-key";
static const char* FIREBASE_DATABASE_URL = "https://compile-test-default-rtdb.firebaseio.com";
static const char* FIREBASE_EMAIL = "compile-test@example.com";
static const char* FIREBASE_PASSWORD = "compile-test-password";

SwitchLinkClient switchlink;
WiFiClientSecure networkClient;
float voltage = 230.0f;
bool relayState = false;
int relayPin = 25;

void setup() {
    networkClient.setInsecure();

    switchlink.begin("compileTestDevice")
        .firebase()
        .apiKey(FIREBASE_API_KEY)
        .databaseUrl(FIREBASE_DATABASE_URL)
        .email(FIREBASE_EMAIL)
        .password(FIREBASE_PASSWORD)
        .client(networkClient);

    switchlink.sensors()
        .add("voltage", voltage)
        .add("frequency", []() { return 50.0f; })
        .add<float>("manualTemperature", nullptr);

    switchlink.controls()
        .add("relay", relayState)
        .add<bool>("relayCallback", [relayPin](bool enabled) {
            digitalWrite(relayPin, enabled ? HIGH : LOW);
        })
        .add<bool>("manualRelay", nullptr);

    switchlink.setSensorValue<float>("manualTemperature", 24.5f);
    switchlink.connect();
}

void loop() {
    switchlink.loop();
}
