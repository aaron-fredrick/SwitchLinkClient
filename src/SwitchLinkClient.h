#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <type_traits>
#include <utility>
#include <new>

class SwitchLinkClient;

enum class SwitchLinkValueType : uint8_t {
    Boolean,
    Int8,
    UInt8,
    Int16,
    UInt16,
    Int32,
    UInt32,
    Int64,
    UInt64,
    Float,
    Double
};

union SwitchLinkValue {
    bool booleanValue;
    int8_t int8Value;
    uint8_t uint8Value;
    int16_t int16Value;
    uint16_t uint16Value;
    int32_t int32Value;
    uint32_t uint32Value;
    int64_t int64Value;
    uint64_t uint64Value;
    float floatValue;
    double doubleValue;

    SwitchLinkValue() : uint64Value(0) {}
};

struct SwitchLinkSensorInfo {
    char name[32];
    char firebaseKey[34];
    SwitchLinkValueType type;
};

struct SwitchLinkControlInfo {
    char name[32];
    char firebaseKey[34];
    SwitchLinkValueType type;
};

class SwitchLinkSensorBuilder {
public:
    template <typename T>
    typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkSensorBuilder&>::type
    add(const char* name, const T& value);

    template <typename Getter>
    typename std::enable_if<
        std::is_arithmetic<decltype(std::declval<Getter>()())>::value,
        SwitchLinkSensorBuilder&
    >::type
    add(const char* name, Getter getter);

    template <typename T, typename Getter>
    typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkSensorBuilder&>::type
    add(const char* name, Getter getter);

    template <typename T>
    typename std::enable_if<
        std::is_arithmetic<typename std::remove_reference<T>::type>::value &&
        !std::is_lvalue_reference<T>::value,
        SwitchLinkSensorBuilder&
    >::type
    add(const char* name, T&& value) = delete;

private:
    friend class SwitchLinkClient;

    explicit SwitchLinkSensorBuilder(SwitchLinkClient& client) : client_(&client) {}

    SwitchLinkClient* client_;
};

class SwitchLinkControlBuilder {
public:
    template <typename T>
    typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkControlBuilder&>::type
    add(const char* name, T& value);

    template <typename T, typename Callback>
    typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkControlBuilder&>::type
    add(const char* name, Callback callback);

    template <typename T>
    typename std::enable_if<std::is_arithmetic<T>::value && !std::is_lvalue_reference<T>::value, SwitchLinkControlBuilder&>::type
    add(const char* name, T&& value) = delete;

private:
    friend class SwitchLinkClient;
    explicit SwitchLinkControlBuilder(SwitchLinkClient& client) : client_(&client) {}
    SwitchLinkClient* client_;
};

class SwitchLinkClient {
public:
    static const size_t MAX_SENSORS = 16;
    static const size_t MAX_CONTROLS = 16;
    static const size_t MAX_CONTROL_NAME_LENGTH = 31;
    static const size_t MAX_SENSOR_NAME_LENGTH = 31;

    SwitchLinkClient();

    // Set the device root name. This does not connect to Firebase.
    SwitchLinkClient& begin(const char* deviceName);

    // Start the sensor-registration builder.
    SwitchLinkSensorBuilder sensors();
    SwitchLinkControlBuilder controls();

    // Process pending network and Firebase work.
    void loop();

    // Connection is not implemented yet; currently validates configuration.
    bool connect();

    const char* deviceName() const;
    size_t sensorCount() const;
    bool lastSensorRegistrationSucceeded() const;
    bool sensorInfo(size_t index, SwitchLinkSensorInfo& info) const;
    bool readSensor(size_t index, SwitchLinkValue& value) const;
    size_t controlCount() const;
    bool controlInfo(size_t index, SwitchLinkControlInfo& info) const;
    bool applyControlValue(size_t index, const SwitchLinkValue& value);
    bool lastControlRegistrationSucceeded() const;

private:
    friend class SwitchLinkSensorBuilder;
    friend class SwitchLinkControlBuilder;

    union CallbackStorage {
        long double alignment;
        void* pointer;
        uint64_t integer;
        uint8_t bytes[32];
    };

    struct ControlEntry {
        SwitchLinkControlInfo info;
        void* reference;
        void (*writeReference)(void*, const SwitchLinkValue&);
        CallbackStorage callback;
        void (*invokeCallback)(void*, const SwitchLinkValue&);
    };

    struct SensorEntry {
        SwitchLinkSensorInfo info;
        const void* reference;
        void (*readReference)(const void*, SwitchLinkValue&);
        void (*getter)();
        void (*readGetter)(void (*)(), SwitchLinkValue&);
    };

    template <typename T>
    static SwitchLinkValueType valueType();

    template <typename T>
    static void readReferenceValue(const void* source, SwitchLinkValue& output);

    template <typename T, typename R>
    static void readGetterValue(void (*getter)(), SwitchLinkValue& output);

    template <typename T>
    static void assignValue(T value, SwitchLinkValue& output);
    template <typename T> static T extractValue(const SwitchLinkValue& value);
    template <typename T> static void writeControlReference(void* destination, const SwitchLinkValue& value);
    template <typename T, typename Callback> static void invokeControlCallback(void* callback, const SwitchLinkValue& value);
    bool addReferenceControl(const char* name, void* reference, SwitchLinkValueType type, void (*writer)(void*, const SwitchLinkValue&));
    bool addControlEntry(const char* name, SwitchLinkValueType type, void* reference, void (*writer)(void*, const SwitchLinkValue&), void (*invoker)(void*, const SwitchLinkValue&));

    bool addReferenceSensor(const char* name, const void* reference,
                            SwitchLinkValueType type,
                            void (*reader)(const void*, SwitchLinkValue&));

    bool addGetterSensor(const char* name, void (*getter)(),
                         SwitchLinkValueType type,
                         void (*reader)(void (*)(), SwitchLinkValue&));

    bool addSensorEntry(const char* name, SwitchLinkValueType type,
                        const void* reference,
                        void (*readReference)(const void*, SwitchLinkValue&),
                        void (*getter)(),
                        void (*readGetter)(void (*)(), SwitchLinkValue&));

    const char* deviceName_;
    SensorEntry sensors_[MAX_SENSORS];
    ControlEntry controls_[MAX_CONTROLS];
    size_t sensorCount_;
    size_t controlCount_;
    bool lastSensorRegistrationSucceeded_;
    bool lastControlRegistrationSucceeded_;
};

// ---- Template implementation ------------------------------------------------

template <typename T>
SwitchLinkValueType SwitchLinkClient::valueType() {
    typedef typename std::remove_cv<T>::type ValueT;
    static_assert(std::is_arithmetic<ValueT>::value, "Sensor values must be arithmetic types");

    if (std::is_same<ValueT, bool>::value) return SwitchLinkValueType::Boolean;
    if (std::is_floating_point<ValueT>::value) {
        return sizeof(ValueT) == sizeof(float)
            ? SwitchLinkValueType::Float
            : SwitchLinkValueType::Double;
    }

    if (std::is_signed<ValueT>::value) {
        if (sizeof(ValueT) == 1) return SwitchLinkValueType::Int8;
        if (sizeof(ValueT) == 2) return SwitchLinkValueType::Int16;
        if (sizeof(ValueT) == 4) return SwitchLinkValueType::Int32;
        return SwitchLinkValueType::Int64;
    }

    if (sizeof(ValueT) == 1) return SwitchLinkValueType::UInt8;
    if (sizeof(ValueT) == 2) return SwitchLinkValueType::UInt16;
    if (sizeof(ValueT) == 4) return SwitchLinkValueType::UInt32;
    return SwitchLinkValueType::UInt64;
}

template <typename T>
void SwitchLinkClient::assignValue(T value, SwitchLinkValue& output) {
    typedef typename std::remove_cv<T>::type ValueT;
    if (std::is_same<ValueT, bool>::value) {
        output.booleanValue = static_cast<bool>(value);
    } else if (std::is_floating_point<ValueT>::value) {
        if (sizeof(ValueT) == sizeof(float)) {
            output.floatValue = static_cast<float>(value);
        } else {
            output.doubleValue = static_cast<double>(value);
        }
    } else if (std::is_signed<ValueT>::value) {
        if (sizeof(ValueT) == 1) output.int8Value = static_cast<int8_t>(value);
        else if (sizeof(ValueT) == 2) output.int16Value = static_cast<int16_t>(value);
        else if (sizeof(ValueT) == 4) output.int32Value = static_cast<int32_t>(value);
        else output.int64Value = static_cast<int64_t>(value);
    } else {
        if (sizeof(ValueT) == 1) output.uint8Value = static_cast<uint8_t>(value);
        else if (sizeof(ValueT) == 2) output.uint16Value = static_cast<uint16_t>(value);
        else if (sizeof(ValueT) == 4) output.uint32Value = static_cast<uint32_t>(value);
        else output.uint64Value = static_cast<uint64_t>(value);
    }
}

template <typename T>
void SwitchLinkClient::readReferenceValue(const void* source, SwitchLinkValue& output) {
    const T* value = static_cast<const T*>(source);
    assignValue<T>(*value, output);
}

template <typename T, typename R>
void SwitchLinkClient::readGetterValue(void (*getter)(), SwitchLinkValue& output) {
    R (*typedGetter)() = reinterpret_cast<R (*)()>(getter);
    assignValue<T>(static_cast<T>(typedGetter()), output);
}

template <typename T>
typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkSensorBuilder&>::type
SwitchLinkSensorBuilder::add(const char* name, const T& value) {
    typedef typename std::remove_cv<T>::type ValueT;
    client_->addReferenceSensor(
        name,
        &value,
        SwitchLinkClient::valueType<ValueT>(),
        &SwitchLinkClient::readReferenceValue<ValueT>
    );
    return *this;
}

template <typename Getter>
typename std::enable_if<
    std::is_arithmetic<decltype(std::declval<Getter>()())>::value,
    SwitchLinkSensorBuilder&
>::type
SwitchLinkSensorBuilder::add(const char* name, Getter getter) {
    typedef decltype(std::declval<Getter>()()) ReturnT;
    typedef typename std::remove_cv<ReturnT>::type ValueT;
    static_assert(std::is_convertible<Getter, ReturnT (*)()>::value,
                  "Getter must be a function pointer or a non-capturing lambda");
    ReturnT (*function)() = static_cast<ReturnT (*)()>(getter);
    client_->addGetterSensor(
        name,
        reinterpret_cast<void (*)()>(function),
        SwitchLinkClient::valueType<ValueT>(),
        &SwitchLinkClient::readGetterValue<ValueT, ReturnT>
    );
    return *this;
}

template <typename T, typename Getter>
typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkSensorBuilder&>::type
SwitchLinkSensorBuilder::add(const char* name, Getter getter) {
    typedef decltype(std::declval<Getter>()()) ReturnT;
    typedef typename std::remove_cv<ReturnT>::type ReturnValueT;
    typedef typename std::remove_cv<T>::type ValueT;
    static_assert(std::is_arithmetic<ReturnValueT>::value,
                  "Getter must return an arithmetic type");
    static_assert(std::is_convertible<Getter, ReturnT (*)()>::value,
                  "Getter must be a function pointer or a non-capturing lambda");
    static_assert(std::is_convertible<ReturnT, ValueT>::value,
                  "Getter return type must be convertible to the explicitly requested type");

    ReturnT (*function)() = static_cast<ReturnT (*)()>(getter);
    client_->addGetterSensor(
        name,
        reinterpret_cast<void (*)()>(function),
        SwitchLinkClient::valueType<ValueT>(),
        &SwitchLinkClient::readGetterValue<ValueT, ReturnT>
    );
    return *this;
}

template <typename T>
typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkControlBuilder&>::type
SwitchLinkControlBuilder::add(const char* name, T& value) {
    typedef typename std::remove_cv<T>::type ValueT;
    client_->addReferenceControl(name, &value, SwitchLinkClient::valueType<ValueT>(), &SwitchLinkClient::writeControlReference<ValueT>);
    return *this;
}

template <typename T, typename Callback>
typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkControlBuilder&>::type
SwitchLinkControlBuilder::add(const char* name, Callback callback) {
    typedef typename std::remove_cv<T>::type ValueT;
    static_assert(std::is_same<decltype(std::declval<Callback&>()(std::declval<ValueT>())), void>::value, "Control callback must accept the value and return void");
    static_assert(std::is_trivially_copyable<Callback>::value, "Control callback must be trivially copyable");
    static_assert(std::is_trivially_destructible<Callback>::value, "Control callback must be trivially destructible");
    static_assert(sizeof(Callback) <= sizeof(SwitchLinkClient::CallbackStorage), "Control callback exceeds 32-byte inline storage");
    static_assert(alignof(Callback) <= alignof(SwitchLinkClient::CallbackStorage), "Control callback alignment exceeds supported storage");
    if (client_->addControlEntry(name, SwitchLinkClient::valueType<ValueT>(), 0, 0, &SwitchLinkClient::invokeControlCallback<ValueT, Callback>)) {
        SwitchLinkClient::ControlEntry& entry = client_->controls_[client_->controlCount_ - 1];
        new (entry.callback.bytes) Callback(callback);
    }
    return *this;
}

template <typename T>
T SwitchLinkClient::extractValue(const SwitchLinkValue& value) {
    typedef typename std::remove_cv<T>::type ValueT;
    if (std::is_same<ValueT, bool>::value) return static_cast<T>(value.booleanValue);
    if (std::is_floating_point<ValueT>::value) {
        return static_cast<T>(sizeof(ValueT) == sizeof(float) ? static_cast<double>(value.floatValue) : value.doubleValue);
    }
    if (std::is_signed<ValueT>::value) {
        if (sizeof(ValueT) == 1) return static_cast<T>(value.int8Value);
        if (sizeof(ValueT) == 2) return static_cast<T>(value.int16Value);
        if (sizeof(ValueT) == 4) return static_cast<T>(value.int32Value);
        return static_cast<T>(value.int64Value);
    }
    if (sizeof(ValueT) == 1) return static_cast<T>(value.uint8Value);
    if (sizeof(ValueT) == 2) return static_cast<T>(value.uint16Value);
    if (sizeof(ValueT) == 4) return static_cast<T>(value.uint32Value);
    return static_cast<T>(value.uint64Value);
}

template <typename T>
void SwitchLinkClient::writeControlReference(void* destination, const SwitchLinkValue& value) {
    *static_cast<T*>(destination) = extractValue<T>(value);
}

template <typename T, typename Callback>
void SwitchLinkClient::invokeControlCallback(void* callback, const SwitchLinkValue& value) {
    Callback* callable = static_cast<Callback*>(callback);
    (*callable)(extractValue<T>(value));
}
