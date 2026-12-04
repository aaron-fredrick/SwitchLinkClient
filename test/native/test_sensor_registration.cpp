#include <SwitchLinkClient.h>
#include <assert.h>
#include <string.h>

class Client {};

static float readFrequency() {
    return 50.0f;
}

int main() {
    Client networkClient;
    SwitchLinkClient client;
    float voltage = 230.0f;
    int current = 2;

    client.begin("devicePowerMonitor");

    client.firebase()
        .apiKey("test-api-key")
        .databaseUrl("https://example-default-rtdb.firebaseio.com")
        .email("device@example.com")
        .password("test-password")
        .client(networkClient);
    assert(client.lastFirebaseConfigurationSucceeded());
    assert(client.firebaseConfigurationComplete());
    assert(client.connect());
    assert(!client.isConnected()); // Native backend stub does not claim a Firebase session.
    assert(!client._getSensorValueRemote("voltage", 0));
    assert(client.firebaseError() != 0);

    Client invalidNetworkClient;
    SwitchLinkClient invalidFirebaseConfig;
    invalidFirebaseConfig.begin("device");
    invalidFirebaseConfig.firebase()
        .apiKey("valid-key")
        .databaseUrl("https://example-default-rtdb.firebaseio.com")
        .email("device@example.com")
        .password("");
    assert(!invalidFirebaseConfig.lastFirebaseConfigurationSucceeded());
    invalidFirebaseConfig.firebase().client(invalidNetworkClient);
    assert(!invalidFirebaseConfig.firebaseConfigurationComplete());
    assert(!invalidFirebaseConfig.connect());

    client.sensors()
        .add("voltage", voltage)
        .add("current", current)
        .add("apparentPower", []() { return 460.0f; })
        .add<float>("frequency", readFrequency)
        .add<double>("scaledFrequency", []() { return 50.5f; });

    assert(client.sensorCount() == 5);
    assert(client.lastSensorRegistrationSucceeded());

    SwitchLinkSensorInfo info;
    assert(client.sensorInfo(0, info));
    assert(strcmp(info.name, "voltage") == 0);
    assert(strcmp(info.firebaseKey, "w_voltage") == 0);
    assert(info.type == SwitchLinkValueType::Float);

    SwitchLinkValue value;
    assert(client.readSensor(0, value));
    assert(value.floatValue == 230.0f);

    voltage = 240.0f;
    assert(client.readSensor(0, value));
    assert(value.floatValue == 240.0f);

    assert(client.readSensor(1, value));
    assert(value.int32Value == 2);

    assert(client.readSensor(2, value));
    assert(value.floatValue == 460.0f);

    assert(client.readSensor(3, value));
    assert(value.floatValue == 50.0f);

    assert(client.readSensor(4, value));
    assert(value.doubleValue == 50.5);

    client.sensors().add("voltage", voltage);
    assert(!client.lastSensorRegistrationSucceeded());
    assert(client.sensorCount() == 5);

    client.sensors().add("invalid/name", voltage);
    assert(!client.lastSensorRegistrationSucceeded());
    assert(client.sensorCount() == 5);

    SwitchLinkClient capacityTest;
    capacityTest.begin("capacityTest");
    int sharedValue = 7;
    for (size_t i = 0; i < SwitchLinkClient::MAX_SENSORS; ++i) {
        char name[16];
        // Names are unique and fit the supported key length.
        name[0] = 's';
        name[1] = '0' + static_cast<char>(i / 10);
        name[2] = '0' + static_cast<char>(i % 10);
        name[3] = '\0';
        capacityTest.sensors().add(name, sharedValue);
        assert(capacityTest.lastSensorRegistrationSucceeded());
    }

    capacityTest.sensors().add("overflow", sharedValue);
    assert(!capacityTest.lastSensorRegistrationSucceeded());
    assert(capacityTest.sensorCount() == SwitchLinkClient::MAX_SENSORS);

    SwitchLinkClient stringSensorTest;
    stringSensorTest.sensors().addString("lastPressed");
    assert(stringSensorTest.lastSensorRegistrationSucceeded());
    SwitchLinkSensorInfo stringInfo;
    assert(stringSensorTest.sensorInfo(0, stringInfo));
    assert(stringInfo.type == SwitchLinkValueType::StringValue);
    assert(strcmp(stringInfo.firebaseKey, "w_lastPressed") == 0);
    char timestamp[64];
    assert(stringSensorTest.readSensorString(0, timestamp, sizeof(timestamp)));
    assert(strcmp(timestamp, "") == 0);
    assert(stringSensorTest.setSensorStringValue("lastPressed", "2026-12-04 01:50:32.427"));
    assert(stringSensorTest.readSensorString(0, timestamp, sizeof(timestamp)));
    assert(strcmp(timestamp, "2026-12-04 01:50:32.427") == 0);
    assert(!stringSensorTest.setSensorStringValue("lastPressed", "this timestamp is deliberately much longer than the supported sixty-three character payload limit"));
    assert(!stringSensorTest.setSensorStringValue("missing", "text"));

    SwitchLinkClient controlTest;
    bool relay = false;
    int relayPin = 25;
    int callbackValue = 0;
    controlTest.controls()
        .add("relay", relay)
        .add<bool>("callbackRelay", [relayPin, &callbackValue](bool state) {
            callbackValue = state ? relayPin : 0;
        });
    assert(controlTest.controlCount() == 2);
    assert(controlTest.lastControlRegistrationSucceeded());

    SwitchLinkControlInfo controlInfo;
    assert(controlTest.controlInfo(0, controlInfo));
    assert(strcmp(controlInfo.name, "relay") == 0);
    assert(strcmp(controlInfo.firebaseKey, "r_relay") == 0);
    assert(controlInfo.type == SwitchLinkValueType::Boolean);

    SwitchLinkValue command;
    command.booleanValue = true;
    assert(controlTest.applyControlValue(0, command));
    assert(relay);
    assert(controlTest.applyControlValue(1, command));
    assert(callbackValue == 25);

    command.booleanValue = false;
    assert(controlTest.applyControlValue(1, command));
    assert(callbackValue == 0);

    SwitchLinkClient manualTest;
    manualTest.sensors()
        .add<float>("ambient", nullptr)
        .add<uint8_t>("smallCount", nullptr)
        .add<int>("wholeCount", nullptr);
    manualTest.controls().add<bool>("remoteRelay", nullptr);
    assert(manualTest.sensorCount() == 3);
    assert(manualTest.controlCount() == 1);

    SwitchLinkSensorInfo manualSensorInfo;
    assert(manualTest.sensorInfo(0, manualSensorInfo));
    assert(strcmp(manualSensorInfo.firebaseKey, "w_ambient") == 0);
    assert(manualSensorInfo.type == SwitchLinkValueType::Float);

    SwitchLinkControlInfo manualControlInfo;
    assert(manualTest.controlInfo(0, manualControlInfo));
    assert(strcmp(manualControlInfo.firebaseKey, "r_remoteRelay") == 0);
    assert(manualControlInfo.type == SwitchLinkValueType::Boolean);

    SwitchLinkValue manualValue;
    assert(manualTest.readSensor(0, manualValue));
    assert(manualValue.floatValue == 0.0f); // Manual sensors start with their type default.
    assert(manualTest.readSensor(1, manualValue));
    assert(manualValue.uint8Value == 0);
    assert(manualTest.readSensor(2, manualValue));
    assert(manualValue.int32Value == 0);
    assert(manualTest.setSensorValue<float>("ambient", 24.75f));
    assert(manualTest.readSensor(0, manualValue));
    assert(manualValue.floatValue == 24.75f);
    assert(manualTest.setSensorValue("ambient", 24.75));
    assert(manualTest.readSensor(0, manualValue));
    assert(manualValue.floatValue == 24.75f);
    assert(!manualTest.setSensorValue("ambient", true));
    assert(manualTest.setSensorValue("smallCount", 255));
    assert(manualTest.readSensor(1, manualValue));
    assert(manualValue.uint8Value == 255);
    assert(!manualTest.setSensorValue("smallCount", 256));
    assert(!manualTest.setSensorValue("smallCount", -1));
    assert(!manualTest.setSensorValue("wholeCount", 12.0));

    SwitchLinkControlValue unavailable = manualTest.getControlValue("remoteRelay");
    assert(!unavailable.isValid());

    manualValue.booleanValue = true;
    assert(manualTest.applyControlValue(0, manualValue));
    SwitchLinkControlValue received = manualTest.getControlValue("remoteRelay");
    assert(received.isValid());
    bool remoteRelay = received;
    assert(remoteRelay);

    bool directRelay = manualTest.getControlValue("remoteRelay");
    assert(directRelay);

    SwitchLinkControlValue explicitlyTyped = manualTest.getControlValue<bool>("remoteRelay");
    assert(explicitlyTyped.isValid());
    bool explicitlyTypedRelay = explicitlyTyped;
    assert(explicitlyTypedRelay);

    SwitchLinkControlValue wrongType = manualTest.getControlValue<int>("remoteRelay");
    assert(!wrongType.isValid());

    // Named sensor reads work with variable, getter and manually stored sensors.
    SwitchLinkClient sensorReadTest;
    float liveSensor = 12.5f;
    sensorReadTest.sensors()
        .add("live", liveSensor)
        .add("calculated", []() { return 18.25; })
        .add<int>("manual", nullptr)
        .addString("text", "ready");
    float liveRead = sensorReadTest._getSensorValueLocal("live");
    assert(liveRead == 12.5f);
    liveSensor = 13.0f;
    assert(static_cast<float>(sensorReadTest._getSensorValueLocal<float>("live")) == 13.0f);
    double calculatedRead = sensorReadTest._getSensorValueLocal("calculated");
    assert(calculatedRead == 18.25);
    assert(sensorReadTest._getSensorValueLocal<int>("manual").isValid());
    assert(static_cast<int>(sensorReadTest._getSensorValueLocal("manual")) == 0);
    assert(!sensorReadTest._getSensorValueLocal<double>("live").isValid());
    assert(!sensorReadTest._getSensorValueLocal("missing").isValid());
    assert(!sensorReadTest._getSensorValueLocal("text").isValid());
    char textRead[16];
    assert(sensorReadTest._getSensorValueLocal("text", textRead, sizeof(textRead)));
    assert(strcmp(textRead, "ready") == 0);
    assert(!sensorReadTest._getSensorValueLocal("missing", textRead, sizeof(textRead)));

    // Local control updates use the same registered variable/callback/manual dispatch.
    SwitchLinkClient localControlTest;
    bool localRelay = false;
    int callbackResult = 0;
    localControlTest.controls()
        .add("relay", localRelay)
        .add<int>("callback", [&callbackResult](int value) { callbackResult = value; })
        .add<bool>("manual", nullptr);
    assert(localControlTest._setControlValueLocal("relay", true));
    assert(localRelay);
    assert(localControlTest._setControlValueLocal("callback", 42));
    assert(callbackResult == 42);
    assert(localControlTest._setControlValueLocal("manual", true));
    assert(static_cast<bool>(localControlTest.getControlValue("manual")));
    assert(!localControlTest._setControlValueLocal("relay", 1));
    assert(!localControlTest._setControlValueLocal("missing", true));
    assert(!localControlTest._setControlValueRemote("relay", true));

    return 0;
}
