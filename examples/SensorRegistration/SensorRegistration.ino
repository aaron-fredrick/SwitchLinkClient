#include <SwitchLinkClient.h>

SwitchLinkClient switchlink;

float voltage = 230.4f;
float current = 2.1f;

float readFrequency() {
    return 50.0f;
}

void setup() {
    Serial.begin(115200);

    switchlink.begin("devicePowerMonitor");

    // 1. Variable reference: type is deduced; latest variable value is read.
    switchlink.sensors().add("voltage", voltage);

    // 2. Getter callback: return type is deduced.
    switchlink.sensors().add("current", []() {
        return current;
    });

    // 3. Getter callback: type is explicitly declared.
    switchlink.sensors().add<float>("frequency", readFrequency);

    // Registration is local for now. Firebase publishing is not implemented yet.
    Serial.print("Registered sensors: ");
    Serial.println(static_cast<unsigned int>(switchlink.sensorCount()));
}

void loop() {
    switchlink.loop();
}
