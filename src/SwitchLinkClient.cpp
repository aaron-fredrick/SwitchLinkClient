#include "SwitchLinkClient.h"

SwitchLinkClient::SwitchLinkClient()
    : deviceName_(0), sensorCount_(0), lastSensorRegistrationSucceeded_(false) {
}

SwitchLinkClient& SwitchLinkClient::begin(const char* deviceName) {
    deviceName_ = deviceName;
    return *this;
}

SwitchLinkSensorBuilder SwitchLinkClient::sensors() {
    return SwitchLinkSensorBuilder(*this);
}

void SwitchLinkClient::loop() {
    // Firebase/network processing will be added in the backend implementation.
}

bool SwitchLinkClient::connect() {
    // This scaffold validates configuration only; it does not connect yet.
    return deviceName_ != 0 && deviceName_[0] != '\0';
}

const char* SwitchLinkClient::deviceName() const {
    return deviceName_;
}

size_t SwitchLinkClient::sensorCount() const {
    return sensorCount_;
}

bool SwitchLinkClient::lastSensorRegistrationSucceeded() const {
    return lastSensorRegistrationSucceeded_;
}

bool SwitchLinkClient::sensorInfo(size_t index, SwitchLinkSensorInfo& info) const {
    if (index >= sensorCount_) return false;
    info = sensors_[index].info;
    return true;
}

bool SwitchLinkClient::readSensor(size_t index, SwitchLinkValue& value) const {
    if (index >= sensorCount_) return false;

    const SensorEntry& entry = sensors_[index];
    if (entry.readReference != 0) {
        entry.readReference(entry.reference, value);
        return true;
    }

    if (entry.readGetter != 0 && entry.getter != 0) {
        entry.readGetter(entry.getter, value);
        return true;
    }

    return false;
}

bool SwitchLinkClient::addReferenceSensor(
    const char* name,
    const void* reference,
    SwitchLinkValueType type,
    void (*reader)(const void*, SwitchLinkValue&)
) {
    return addSensorEntry(name, type, reference, reader, 0, 0);
}

bool SwitchLinkClient::addGetterSensor(
    const char* name,
    void (*getter)(),
    SwitchLinkValueType type,
    void (*reader)(void (*)(), SwitchLinkValue&)
) {
    return addSensorEntry(name, type, 0, 0, getter, reader);
}

bool SwitchLinkClient::addSensorEntry(
    const char* name,
    SwitchLinkValueType type,
    const void* reference,
    void (*readReference)(const void*, SwitchLinkValue&),
    void (*getter)(),
    void (*readGetter)(void (*)(), SwitchLinkValue&)
) {
    lastSensorRegistrationSucceeded_ = false;
    if (name == 0 || name[0] == '\0') return false;
    if (strlen(name) > MAX_SENSOR_NAME_LENGTH) return false;
    if (sensorCount_ >= MAX_SENSORS) return false;

    // Firebase Realtime Database keys cannot contain these characters.
    for (const char* p = name; *p != '\0'; ++p) {
        if (*p == '.' || *p == '#' || *p == '$' ||
            *p == '[' || *p == ']' || *p == '/') {
            return false;
        }
    }

    for (size_t i = 0; i < sensorCount_; ++i) {
        if (strcmp(sensors_[i].info.name, name) == 0) return false;
    }

    SensorEntry& entry = sensors_[sensorCount_];
    strncpy(entry.info.name, name, sizeof(entry.info.name) - 1);
    entry.info.name[sizeof(entry.info.name) - 1] = '\0';

    // SwitchLink device-published telemetry uses the w_ prefix.
    entry.info.firebaseKey[0] = 'w';
    entry.info.firebaseKey[1] = '_';
    strncpy(entry.info.firebaseKey + 2, name, sizeof(entry.info.firebaseKey) - 3);
    entry.info.firebaseKey[sizeof(entry.info.firebaseKey) - 1] = '\0';

    entry.info.type = type;
    entry.reference = reference;
    entry.readReference = readReference;
    entry.getter = getter;
    entry.readGetter = readGetter;

    ++sensorCount_;
    lastSensorRegistrationSucceeded_ = true;
    return true;
}
