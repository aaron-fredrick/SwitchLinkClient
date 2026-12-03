#include "FirebaseTelemetryAndControls.h"

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <SwitchLinkClient.h>
#include <time.h>
#include <sys/time.h>
#include <string.h>
#include "secrets.h"

namespace {

static const uint8_t LED_PIN = 13;
static const uint8_t RELAY_PIN = 25;
static const uint8_t SWITCH_PINS[4] = {34, 35, 39, 36};

WiFiClientSecure firebaseNetworkClient;
#ifdef SWITCHLINK_USE_SSE
WiFiClientSecure firebaseStreamClient;
#endif
SwitchLinkClient switchlink;

bool reportedReady = false;
char lastPrintedError[128] = {0};

TaskHandle_t switchTaskHandle = 0;

void switchEventTask(void* parameter);

void IRAM_ATTR notifySwitchTaskFromIsr(uint32_t switchBit) {
    if (switchTaskHandle == 0) return;

    BaseType_t higherPriorityTaskWoken = pdFALSE;
    xTaskNotifyFromISR(switchTaskHandle, switchBit, eSetBits, &higherPriorityTaskWoken);
    if (higherPriorityTaskWoken == pdTRUE) portYIELD_FROM_ISR();
}

void IRAM_ATTR onS1Falling() { notifySwitchTaskFromIsr(1UL << 0); }
void IRAM_ATTR onS2Falling() { notifySwitchTaskFromIsr(1UL << 1); }
void IRAM_ATTR onS3Falling() { notifySwitchTaskFromIsr(1UL << 2); }
void IRAM_ATTR onS4Falling() { notifySwitchTaskFromIsr(1UL << 3); }

typedef void (*SwitchIsr)();
static SwitchIsr const SWITCH_ISRS[4] = {
    onS1Falling, onS2Falling, onS3Falling, onS4Falling
};

void registerSwitchSensors() {
    switchlink.sensors()
        .addString("sw1")
        .addString("sw2")
        .addString("sw3")
        .addString("sw4");
}

void registerSwitchInputs() {
    if (xTaskCreate(switchEventTask, "switch-events", 3072, 0, 2, &switchTaskHandle) != pdPASS) {
        switchTaskHandle = 0;
        Serial.println("[SWITCH] Failed to create switch event task; interrupts not attached");
        return;
    }

    for (uint8_t i = 0; i < 4; ++i) {
        // GPIO34/35/39/36 have no internal pull resistors. Each switch needs
        // an external pull-up to 3.3 V and connects its GPIO to GND when pressed.
        pinMode(SWITCH_PINS[i], INPUT);
        attachInterrupt(digitalPinToInterrupt(SWITCH_PINS[i]), SWITCH_ISRS[i], FALLING);
    }
}

void switchEventTask(void*) {
    const char* names[4] = {"sw1", "sw2", "sw3", "sw4"};

    for (;;) {
        uint32_t pendingBits = 0;
        xTaskNotifyWait(0, 0xFFFFFFFFUL, &pendingBits, portMAX_DELAY);

        for (uint8_t i = 0; i < 4; ++i) {
            if ((pendingBits & (1UL << i)) == 0) continue;

            timeval now;
            if (gettimeofday(&now, 0) != 0 || now.tv_sec < 1700000000) {
                Serial.println("[SWITCH] Ignored press: system time has not synchronised");
                continue;
            }

            struct tm localTime;
            if (localtime_r(&now.tv_sec, &localTime) == 0) continue;

            char timestampText[32];
            char dateTime[24];
            strftime(dateTime, sizeof(dateTime), "%Y-%m-%d %H:%M:%S", &localTime);
            snprintf(timestampText, sizeof(timestampText), "%s.%03ld",
                     dateTime, static_cast<long>(now.tv_usec / 1000));

            if (!switchlink.setSensorStringValue(names[i], timestampText)) {
                Serial.print("[SWITCH] Failed to update sensor ");
                Serial.println(names[i]);
                continue;
            }

            Serial.print("[SWITCH] ");
            Serial.print(names[i]);
            Serial.print(" last pressed: ");
            Serial.println(timestampText);
        }
    }
}

} // namespace

void setupApplication() {
    Serial.begin(115200);

    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LOW);

    pinMode(RELAY_PIN, OUTPUT);
    digitalWrite(RELAY_PIN, HIGH); // Active-low relay: HIGH keeps it de-energised.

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

    // Use the Colombo timezone when formatting human-readable switch timestamps.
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

    switchlink.controls()
        .add<bool>("led", [](bool enabled) {
            digitalWrite(LED_PIN, enabled ? HIGH : LOW);
            Serial.print("[CONTROL] led: ");
            Serial.println(enabled ? "ON" : "OFF");
        })
        .add<bool>("relay", [](bool enabled) {
            // The relay module is active-low: LOW energises the relay.
            digitalWrite(RELAY_PIN, enabled ? LOW : HIGH);
            Serial.print("[CONTROL] relay: ");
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

void loopApplication() {
    switchlink.loop();

    if (switchlink.isConnected() && !reportedReady) {
        reportedReady = true;
        Serial.println("Firebase authenticated; waiting for r_led and r_relay");
    }

    const char* error = switchlink.firebaseError();
    if (error && error[0] != '\0' && strcmp(error, lastPrintedError) != 0) {
        strncpy(lastPrintedError, error, sizeof(lastPrintedError) - 1);
        lastPrintedError[sizeof(lastPrintedError) - 1] = '\0';
        Serial.print("Firebase: ");
        Serial.println(error);
    }
}
