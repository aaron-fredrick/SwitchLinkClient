#include "SwitchLinkClient.h"
#include "detail/FirebaseBackend.h"
#include <new>

SwitchLinkClient::SwitchLinkClient()
    : deviceName_(0), sensorCount_(0), controlCount_(0), lastSensorRegistrationSucceeded_(false), lastControlRegistrationSucceeded_(false),
      firebaseNetworkClient_(0), firebaseBackend_(0), firebaseConfigMask_(0), lastFirebaseConfigurationSucceeded_(false) {
    firebaseApiKey_[0] = '\0';
    firebaseDatabaseUrl_[0] = '\0';
    firebaseEmail_[0] = '\0';
    firebasePassword_[0] = '\0';
}

SwitchLinkClient::~SwitchLinkClient() {
    delete firebaseBackend_;
}

SwitchLinkClient& SwitchLinkClient::begin(const char* deviceName) {
    deviceName_ = deviceName;
    return *this;
}

SwitchLinkFirebaseBuilder SwitchLinkClient::firebase() { return SwitchLinkFirebaseBuilder(*this); }

SwitchLinkSensorBuilder SwitchLinkClient::sensors() { return SwitchLinkSensorBuilder(*this); }
SwitchLinkControlBuilder SwitchLinkClient::controls() { return SwitchLinkControlBuilder(*this); }

void SwitchLinkClient::loop() {
    if (firebaseBackend_ != 0) firebaseBackend_->loop();
}

bool SwitchLinkClient::connect() {
    if (deviceName_ == 0 || deviceName_[0] == '\0' ||
        firebaseConfigMask_ != 0x0F || firebaseNetworkClient_ == 0) return false;
    if (firebaseBackend_ != 0) return true;

    firebaseBackend_ = new (std::nothrow) SwitchLinkFirebaseBackend(
        *this, *firebaseNetworkClient_, firebaseApiKey_, firebaseDatabaseUrl_,
        firebaseEmail_, firebasePassword_);
    if (firebaseBackend_ == 0) return false;
    firebaseBackend_->begin();
    return true;
}

bool SwitchLinkClient::isConnected() {
    return firebaseBackend_ != 0 && firebaseBackend_->ready();
}

const char* SwitchLinkClient::firebaseError() const {
    return firebaseBackend_ != 0 ? firebaseBackend_->lastError() : "Firebase backend has not been started";
}

bool SwitchLinkClient::lastFirebaseConfigurationSucceeded() const {
    return lastFirebaseConfigurationSucceeded_;
}

bool SwitchLinkClient::firebaseConfigurationComplete() const {
    return firebaseConfigMask_ == 0x0F && firebaseNetworkClient_ != 0;
}

bool SwitchLinkClient::setFirebaseString(char* destination, size_t capacity, const char* value, uint8_t fieldMask) {
    if (firebaseBackend_ != 0) {
        lastFirebaseConfigurationSucceeded_ = false;
        return false;
    }
    firebaseConfigMask_ = static_cast<uint8_t>(firebaseConfigMask_ & ~fieldMask);
    lastFirebaseConfigurationSucceeded_ = false;
    if (value == 0 || value[0] == '\0') {
        destination[0] = '\0';
        return false;
    }
    const size_t length = strlen(value);
    if (length >= capacity) {
        destination[0] = '\0';
        return false;
    }
    memcpy(destination, value, length + 1);
    firebaseConfigMask_ = static_cast<uint8_t>(firebaseConfigMask_ | fieldMask);
    lastFirebaseConfigurationSucceeded_ = true;
    return true;
}

void SwitchLinkClient::setFirebaseNetworkClient(Client& networkClient) {
    if (firebaseBackend_ == 0) firebaseNetworkClient_ = &networkClient;
}

SwitchLinkFirebaseBuilder& SwitchLinkFirebaseBuilder::apiKey(const char* value) {
    client_->setFirebaseString(client_->firebaseApiKey_, SwitchLinkClient::FIREBASE_API_KEY_CAPACITY, value, 0x01);
    return *this;
}

SwitchLinkFirebaseBuilder& SwitchLinkFirebaseBuilder::databaseUrl(const char* value) {
    client_->setFirebaseString(client_->firebaseDatabaseUrl_, SwitchLinkClient::FIREBASE_DATABASE_URL_CAPACITY, value, 0x02);
    return *this;
}

SwitchLinkFirebaseBuilder& SwitchLinkFirebaseBuilder::email(const char* value) {
    client_->setFirebaseString(client_->firebaseEmail_, SwitchLinkClient::FIREBASE_EMAIL_CAPACITY, value, 0x04);
    return *this;
}

SwitchLinkFirebaseBuilder& SwitchLinkFirebaseBuilder::password(const char* value) {
    client_->setFirebaseString(client_->firebasePassword_, SwitchLinkClient::FIREBASE_PASSWORD_CAPACITY, value, 0x08);
    return *this;
}

SwitchLinkFirebaseBuilder& SwitchLinkFirebaseBuilder::client(Client& networkClient) {
    client_->setFirebaseNetworkClient(networkClient);
    return *this;
}

const char* SwitchLinkClient::deviceName() const { return deviceName_; }
size_t SwitchLinkClient::sensorCount() const { return sensorCount_; }
bool SwitchLinkClient::lastSensorRegistrationSucceeded() const { return lastSensorRegistrationSucceeded_; }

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
    if (entry.usesManualValue && entry.hasManualValue) {
        value = entry.manualValue;
        return true;
    }
    return false;
}

size_t SwitchLinkClient::controlCount() const { return controlCount_; }
bool SwitchLinkClient::lastControlRegistrationSucceeded() const { return lastControlRegistrationSucceeded_; }

bool SwitchLinkClient::controlInfo(size_t index, SwitchLinkControlInfo& info) const {
    if (index >= controlCount_) return false;
    info = controls_[index].info;
    return true;
}

bool SwitchLinkClient::applyControlValue(size_t index, const SwitchLinkValue& value) {
    if (index >= controlCount_) return false;
    ControlEntry& entry = controls_[index];
    if (entry.writeReference != 0) {
        entry.writeReference(entry.reference, value);
        return true;
    }
    if (entry.invokeCallback != 0) {
        entry.invokeCallback(entry.callback.bytes, value);
        return true;
    }
    if (entry.usesManualValue) {
        entry.manualValue = value;
        entry.hasManualValue = true;
        return true;
    }
    return false;
}

bool SwitchLinkClient::addReferenceControl(const char* name, void* reference, SwitchLinkValueType type, void (*writer)(void*, const SwitchLinkValue&)) {
    return addControlEntry(name, type, reference, writer, 0);
}

bool SwitchLinkClient::addControlEntry(const char* name, SwitchLinkValueType type, void* reference, void (*writer)(void*, const SwitchLinkValue&), void (*invoker)(void*, const SwitchLinkValue&)) {
    lastControlRegistrationSucceeded_ = false;
    if (name == 0 || name[0] == '\0' || strlen(name) > MAX_CONTROL_NAME_LENGTH || controlCount_ >= MAX_CONTROLS) return false;
    for (const char* p = name; *p != '\0'; ++p) {
        if (*p == '.' || *p == '#' || *p == '$' || *p == '[' || *p == ']' || *p == '/') return false;
    }
    for (size_t i = 0; i < controlCount_; ++i) {
        if (strcmp(controls_[i].info.name, name) == 0) return false;
    }
    ControlEntry& entry = controls_[controlCount_];
    strncpy(entry.info.name, name, sizeof(entry.info.name) - 1);
    entry.info.name[sizeof(entry.info.name) - 1] = '\0';
    entry.info.firebaseKey[0] = 'r';
    entry.info.firebaseKey[1] = '_';
    strncpy(entry.info.firebaseKey + 2, name, sizeof(entry.info.firebaseKey) - 3);
    entry.info.firebaseKey[sizeof(entry.info.firebaseKey) - 1] = '\0';
    entry.info.type = type;
    entry.reference = reference;
    entry.manualValue = SwitchLinkValue();
    entry.usesManualValue = reference == 0 && writer == 0 && invoker == 0;
    entry.hasManualValue = false;
    entry.writeReference = writer;
    entry.invokeCallback = invoker;
    ++controlCount_;
    lastControlRegistrationSucceeded_ = true;
    return true;
}

bool SwitchLinkClient::addReferenceSensor(const char* name, const void* reference, SwitchLinkValueType type, void (*reader)(const void*, SwitchLinkValue&)) {
    return addSensorEntry(name, type, reference, reader, 0, 0);
}

bool SwitchLinkClient::addGetterSensor(const char* name, void (*getter)(), SwitchLinkValueType type, void (*reader)(void (*)(), SwitchLinkValue&)) {
    return addSensorEntry(name, type, 0, 0, getter, reader);
}

bool SwitchLinkClient::addSensorEntry(const char* name, SwitchLinkValueType type, const void* reference, void (*readReference)(const void*, SwitchLinkValue&), void (*getter)(), void (*readGetter)(void (*)(), SwitchLinkValue&)) {
    lastSensorRegistrationSucceeded_ = false;
    if (name == 0 || name[0] == '\0') return false;
    if (strlen(name) > MAX_SENSOR_NAME_LENGTH || sensorCount_ >= MAX_SENSORS) return false;
    for (const char* p = name; *p != '\0'; ++p) {
        if (*p == '.' || *p == '#' || *p == '$' || *p == '[' || *p == ']' || *p == '/') return false;
    }
    for (size_t i = 0; i < sensorCount_; ++i) {
        if (strcmp(sensors_[i].info.name, name) == 0) return false;
    }
    SensorEntry& entry = sensors_[sensorCount_];
    strncpy(entry.info.name, name, sizeof(entry.info.name) - 1);
    entry.info.name[sizeof(entry.info.name) - 1] = '\0';
    entry.info.firebaseKey[0] = 'w';
    entry.info.firebaseKey[1] = '_';
    strncpy(entry.info.firebaseKey + 2, name, sizeof(entry.info.firebaseKey) - 3);
    entry.info.firebaseKey[sizeof(entry.info.firebaseKey) - 1] = '\0';
    entry.info.type = type;
    entry.reference = reference;
    entry.manualValue = SwitchLinkValue();
    entry.usesManualValue = reference == 0 && readReference == 0 && getter == 0 && readGetter == 0;
    entry.hasManualValue = false;
    entry.readReference = readReference;
    entry.getter = getter;
    entry.readGetter = readGetter;
    ++sensorCount_;
    lastSensorRegistrationSucceeded_ = true;
    return true;
}

bool SwitchLinkClient::setManualSensorValue(const char* name, SwitchLinkValueType type, const SwitchLinkValue& value) {
    if (name == 0) return false;
    for (size_t i = 0; i < sensorCount_; ++i) {
        SensorEntry& entry = sensors_[i];
        if (strcmp(entry.info.name, name) != 0) continue;
        if (!entry.usesManualValue || entry.info.type != type) return false;
        entry.manualValue = value;
        entry.hasManualValue = true;
        return true;
    }
    return false;
}

bool SwitchLinkClient::getManualControlValue(const char* name, SwitchLinkValue& value, SwitchLinkValueType& type) const {
    if (name == 0) return false;
    for (size_t i = 0; i < controlCount_; ++i) {
        const ControlEntry& entry = controls_[i];
        if (strcmp(entry.info.name, name) != 0) continue;
        if (!entry.usesManualValue || !entry.hasManualValue) return false;
        value = entry.manualValue;
        type = entry.info.type;
        return true;
    }
    return false;
}

SwitchLinkControlValue SwitchLinkClient::getControlValue(const char* name) const {
    SwitchLinkValue value;
    SwitchLinkValueType type = SwitchLinkValueType::Boolean;
    const bool valid = getManualControlValue(name, value, type);
    return SwitchLinkControlValue(value, type, valid);
}
