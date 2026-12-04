#include "SwitchLinkClient.h"
#include "detail/FirebaseBackend.h"
#include <new>
#include <float.h>
#include <limits.h>
#include <math.h>
#if defined(ESP32)
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
static portMUX_TYPE switchLinkStringMux = portMUX_INITIALIZER_UNLOCKED;
#endif

SwitchLinkClient::SwitchLinkClient()
    : deviceName_(0), sensorCount_(0), controlCount_(0), lastSensorRegistrationSucceeded_(false), lastControlRegistrationSucceeded_(false),
      firebaseNetworkClient_(0), firebaseStreamClient_(0), firebaseBackend_(0), firebaseConfigMask_(0), lastFirebaseConfigurationSucceeded_(false) {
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

SwitchLinkSensorBuilder& SwitchLinkSensorBuilder::addString(const char* name, const char* initialValue) {
    client_->addStringSensor(name, initialValue);
    return *this;
}
SwitchLinkControlBuilder SwitchLinkClient::controls() { return SwitchLinkControlBuilder(*this); }

void SwitchLinkClient::loop() {
    if (firebaseBackend_ != 0) firebaseBackend_->loop();
}

bool SwitchLinkClient::connect() {
    if (deviceName_ == 0 || deviceName_[0] == '\0' ||
        firebaseConfigMask_ != 0x0F || firebaseNetworkClient_ == 0) return false;
    if (firebaseBackend_ != 0) return true;

    firebaseBackend_ = new (std::nothrow) SwitchLinkFirebaseBackend(
        *this, *firebaseNetworkClient_, firebaseStreamClient_, firebaseApiKey_, firebaseDatabaseUrl_,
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

void SwitchLinkClient::setFirebaseStreamClient(Client& networkClient) {
    if (firebaseBackend_ == 0) firebaseStreamClient_ = &networkClient;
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

SwitchLinkFirebaseBuilder& SwitchLinkFirebaseBuilder::streamClient(Client& networkClient) {
    client_->setFirebaseStreamClient(networkClient);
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

bool SwitchLinkClient::_getSensorValueLocal(
    const char* name, char* destination, size_t capacity) const {
    if (name == 0) return false;
    for (size_t i = 0; i < sensorCount_; ++i) {
        if (strcmp(sensors_[i].info.name, name) != 0) continue;
        return readSensorString(i, destination, capacity);
    }
    return false;
}

SwitchLinkSensorValue SwitchLinkClient::_getSensorValueLocal(const char* name) const {
    SwitchLinkValue value;
    SwitchLinkValueType type = SwitchLinkValueType::Boolean;
    const bool valid = getSensorValueByName(name, value, type);
    return SwitchLinkSensorValue(value, type, valid);
}

bool SwitchLinkClient::_getSensorValueRemote(const char* name, SwitchLinkRemoteValueCallback callback) {
    if (name == 0 || callback == 0 || firebaseBackend_ == 0) return false;
    return firebaseBackend_->requestSensorRead(name, callback);
}

bool SwitchLinkClient::requestRemoteControlWrite(const char* name, SwitchLinkValueType sourceType, const SwitchLinkValue& value) {
    if (firebaseBackend_ == 0 || name == 0) return false;
    for (size_t i = 0; i < controlCount_; ++i) {
        if (strcmp(controls_[i].info.name, name) != 0) continue;
        SwitchLinkValue converted;
        if (!convertSensorValue(sourceType, value, controls_[i].info.type, converted)) return false;
        return firebaseBackend_->requestControlWrite(name, controls_[i].info.type, converted);
    }
    return false;
}

bool SwitchLinkClient::getSensorValueByName(
    const char* name, SwitchLinkValue& value, SwitchLinkValueType& type) const {
    if (name == 0) return false;
    for (size_t i = 0; i < sensorCount_; ++i) {
        if (strcmp(sensors_[i].info.name, name) != 0) continue;
        type = sensors_[i].info.type;
        if (type == SwitchLinkValueType::StringValue) return false;
        return readSensor(i, value);
    }
    return false;
}

bool SwitchLinkClient::readSensorString(size_t index, char* destination, size_t capacity) const {
    if (index >= sensorCount_ || destination == 0 || capacity == 0 ||
        sensors_[index].info.type != SwitchLinkValueType::StringValue) return false;
#if defined(ESP32)
    portENTER_CRITICAL(&switchLinkStringMux);
#endif
    const size_t length = strlen(sensors_[index].stringValue);
    if (length >= capacity) {
#if defined(ESP32)
        portEXIT_CRITICAL(&switchLinkStringMux);
#endif
        return false;
    }
    memcpy(destination, sensors_[index].stringValue, length + 1);
#if defined(ESP32)
    portEXIT_CRITICAL(&switchLinkStringMux);
#endif
    return true;
}

bool SwitchLinkClient::setSensorStringValue(const char* name, const char* value) {
    if (name == 0 || value == 0) return false;
    const size_t length = strlen(value);
    if (length >= 64) return false;
    for (size_t i = 0; i < sensorCount_; ++i) {
        SensorEntry& entry = sensors_[i];
        if (strcmp(entry.info.name, name) != 0) continue;
        if (entry.info.type != SwitchLinkValueType::StringValue || !entry.usesManualValue) return false;
#if defined(ESP32)
        portENTER_CRITICAL(&switchLinkStringMux);
#endif
        memcpy(entry.stringValue, value, length + 1);
        entry.hasManualValue = true;
#if defined(ESP32)
        portEXIT_CRITICAL(&switchLinkStringMux);
#endif
        return true;
    }
    return false;
}

bool SwitchLinkClient::addStringSensor(const char* name, const char* initialValue) {
    if (initialValue == 0 || strlen(initialValue) >= 64) {
        lastSensorRegistrationSucceeded_ = false;
        return false;
    }
    if (!addSensorEntry(name, SwitchLinkValueType::StringValue, 0, 0, 0, 0)) return false;
    SensorEntry& entry = sensors_[sensorCount_ - 1];
    memcpy(entry.stringValue, initialValue, strlen(initialValue) + 1);
    entry.hasManualValue = true;
    return true;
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

bool SwitchLinkClient::addControlEntry(const char* name, SwitchLinkValueType type, void* reference, void (*writer)(void*, const SwitchLinkValue&), void (*invoker)(void*, const SwitchLinkValue&), const SwitchLinkValue& initialValue) {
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
    entry.initialValue = initialValue;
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
    entry.stringValue[0] = '\0';
    entry.usesManualValue = reference == 0 && readReference == 0 && getter == 0 && readGetter == 0;
    entry.hasManualValue = entry.usesManualValue;
    entry.readReference = readReference;
    entry.getter = getter;
    entry.readGetter = readGetter;
    ++sensorCount_;
    lastSensorRegistrationSucceeded_ = true;
    return true;
}

bool SwitchLinkClient::convertSensorValue(
    SwitchLinkValueType sourceType, const SwitchLinkValue& source,
    SwitchLinkValueType targetType, SwitchLinkValue& target) {
    if (sourceType == targetType) {
        target = source;
        return true;
    }

    const bool sourceSigned = sourceType == SwitchLinkValueType::Int8 ||
        sourceType == SwitchLinkValueType::Int16 ||
        sourceType == SwitchLinkValueType::Int32 ||
        sourceType == SwitchLinkValueType::Int64;
    const bool sourceUnsigned = sourceType == SwitchLinkValueType::UInt8 ||
        sourceType == SwitchLinkValueType::UInt16 ||
        sourceType == SwitchLinkValueType::UInt32 ||
        sourceType == SwitchLinkValueType::UInt64;
    const bool sourceFloat = sourceType == SwitchLinkValueType::Float ||
        sourceType == SwitchLinkValueType::Double;

    if (targetType == SwitchLinkValueType::Boolean || sourceType == SwitchLinkValueType::Boolean)
        return false;

    if (targetType == SwitchLinkValueType::Float || targetType == SwitchLinkValueType::Double) {
        long double numeric = 0;
        if (sourceSigned) {
            switch (sourceType) {
                case SwitchLinkValueType::Int8: numeric = source.int8Value; break;
                case SwitchLinkValueType::Int16: numeric = source.int16Value; break;
                case SwitchLinkValueType::Int32: numeric = source.int32Value; break;
                default: numeric = static_cast<long double>(source.int64Value); break;
            }
        } else if (sourceUnsigned) {
            switch (sourceType) {
                case SwitchLinkValueType::UInt8: numeric = source.uint8Value; break;
                case SwitchLinkValueType::UInt16: numeric = source.uint16Value; break;
                case SwitchLinkValueType::UInt32: numeric = source.uint32Value; break;
                default: numeric = static_cast<long double>(source.uint64Value); break;
            }
        } else if (sourceFloat) {
            numeric = sourceType == SwitchLinkValueType::Float
                ? static_cast<long double>(source.floatValue)
                : static_cast<long double>(source.doubleValue);
        } else {
            return false;
        }

        if (targetType == SwitchLinkValueType::Float) {
            if (numeric > FLT_MAX || numeric < -FLT_MAX) return false;
            target.floatValue = static_cast<float>(numeric);
        } else {
            target.doubleValue = static_cast<double>(numeric);
        }
        return true;
    }

    // Integer targets accept only integer sources. This avoids silently truncating
    // fractional sensor readings. 64-bit integer conversions remain exact.
    if (!sourceSigned && !sourceUnsigned) return false;

    if (targetType == SwitchLinkValueType::Int8 ||
        targetType == SwitchLinkValueType::Int16 ||
        targetType == SwitchLinkValueType::Int32 ||
        targetType == SwitchLinkValueType::Int64) {
        int64_t signedValue = 0;
        if (sourceSigned) {
            switch (sourceType) {
                case SwitchLinkValueType::Int8: signedValue = source.int8Value; break;
                case SwitchLinkValueType::Int16: signedValue = source.int16Value; break;
                case SwitchLinkValueType::Int32: signedValue = source.int32Value; break;
                default: signedValue = source.int64Value; break;
            }
        } else {
            uint64_t unsignedValue = 0;
            switch (sourceType) {
                case SwitchLinkValueType::UInt8: unsignedValue = source.uint8Value; break;
                case SwitchLinkValueType::UInt16: unsignedValue = source.uint16Value; break;
                case SwitchLinkValueType::UInt32: unsignedValue = source.uint32Value; break;
                default: unsignedValue = source.uint64Value; break;
            }
            if (unsignedValue > static_cast<uint64_t>(INT64_MAX)) return false;
            signedValue = static_cast<int64_t>(unsignedValue);
        }

        switch (targetType) {
            case SwitchLinkValueType::Int8:
                if (signedValue < INT8_MIN || signedValue > INT8_MAX) return false;
                target.int8Value = static_cast<int8_t>(signedValue); return true;
            case SwitchLinkValueType::Int16:
                if (signedValue < INT16_MIN || signedValue > INT16_MAX) return false;
                target.int16Value = static_cast<int16_t>(signedValue); return true;
            case SwitchLinkValueType::Int32:
                if (signedValue < INT32_MIN || signedValue > INT32_MAX) return false;
                target.int32Value = static_cast<int32_t>(signedValue); return true;
            case SwitchLinkValueType::Int64:
                target.int64Value = signedValue; return true;
            default: return false;
        }
    }

    if (targetType == SwitchLinkValueType::UInt8 ||
        targetType == SwitchLinkValueType::UInt16 ||
        targetType == SwitchLinkValueType::UInt32 ||
        targetType == SwitchLinkValueType::UInt64) {
        uint64_t unsignedValue = 0;
        if (sourceUnsigned) {
            switch (sourceType) {
                case SwitchLinkValueType::UInt8: unsignedValue = source.uint8Value; break;
                case SwitchLinkValueType::UInt16: unsignedValue = source.uint16Value; break;
                case SwitchLinkValueType::UInt32: unsignedValue = source.uint32Value; break;
                default: unsignedValue = source.uint64Value; break;
            }
        } else {
            int64_t signedValue = 0;
            switch (sourceType) {
                case SwitchLinkValueType::Int8: signedValue = source.int8Value; break;
                case SwitchLinkValueType::Int16: signedValue = source.int16Value; break;
                case SwitchLinkValueType::Int32: signedValue = source.int32Value; break;
                default: signedValue = source.int64Value; break;
            }
            if (signedValue < 0) return false;
            unsignedValue = static_cast<uint64_t>(signedValue);
        }

        switch (targetType) {
            case SwitchLinkValueType::UInt8:
                if (unsignedValue > UINT8_MAX) return false;
                target.uint8Value = static_cast<uint8_t>(unsignedValue); return true;
            case SwitchLinkValueType::UInt16:
                if (unsignedValue > UINT16_MAX) return false;
                target.uint16Value = static_cast<uint16_t>(unsignedValue); return true;
            case SwitchLinkValueType::UInt32:
                if (unsignedValue > UINT32_MAX) return false;
                target.uint32Value = static_cast<uint32_t>(unsignedValue); return true;
            case SwitchLinkValueType::UInt64:
                target.uint64Value = unsignedValue; return true;
            default: return false;
        }
    }
    return false;
}

bool SwitchLinkClient::setManualSensorValue(
    const char* name, SwitchLinkValueType sourceType, const SwitchLinkValue& value) {
    if (name == 0) return false;
    for (size_t i = 0; i < sensorCount_; ++i) {
        SensorEntry& entry = sensors_[i];
        if (strcmp(entry.info.name, name) != 0) continue;
        if (!entry.usesManualValue) return false;
        SwitchLinkValue converted;
        if (!convertSensorValue(sourceType, value, entry.info.type, converted)) return false;
        entry.manualValue = converted;
        entry.hasManualValue = true;
        return true;
    }
    return false;
}

bool SwitchLinkClient::setControlValueByName(
    const char* name, SwitchLinkValueType sourceType, const SwitchLinkValue& value) {
    if (name == 0) return false;
    for (size_t i = 0; i < controlCount_; ++i) {
        if (strcmp(controls_[i].info.name, name) != 0) continue;
        SwitchLinkValue converted;
        if (!convertSensorValue(sourceType, value, controls_[i].info.type, converted)) return false;
        return applyControlValue(i, converted);
    }
    return false;
}

bool SwitchLinkClient::controlInitialValue(size_t index, SwitchLinkValue& value) const {
    if (index >= controlCount_) return false;
    value = controls_[index].initialValue;
    return true;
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
