#pragma once

#include <stdint.h>
#include <stddef.h>
#include <cstddef>
#include <string.h>
#include <type_traits>
#include <utility>

class SwitchLinkClient;
class Client;
class SwitchLinkFirebaseBackend;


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
    Double,
    StringValue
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

struct SwitchLinkRemoteValue {
    bool success;
    SwitchLinkValueType type;
    SwitchLinkValue value;
    char text[64];
    SwitchLinkRemoteValue() : success(false), type(SwitchLinkValueType::Boolean), value() { text[0] = '\0'; }
    bool isString() const { return type == SwitchLinkValueType::StringValue; }
};
typedef void (*SwitchLinkRemoteValueCallback)(const SwitchLinkRemoteValue& result);

class SwitchLinkControlValue {
public:
    SwitchLinkControlValue()
        : value_(), type_(SwitchLinkValueType::Boolean), valid_(false) {}
    SwitchLinkControlValue(const SwitchLinkValue& value, SwitchLinkValueType type, bool valid)
        : value_(value), type_(type), valid_(valid) {}
    bool isValid() const { return valid_; }
    template <typename T> operator T() const;
private:
    SwitchLinkValue value_;
    SwitchLinkValueType type_;
    bool valid_;
};

// Sensor and control reads use the same lightweight arithmetic value proxy.
typedef SwitchLinkControlValue SwitchLinkSensorValue;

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

    SwitchLinkSensorBuilder& addString(const char* name, const char* initialValue = "");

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
    typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkSensorBuilder&>::type
    add(const char* name, std::nullptr_t);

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
    typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkControlBuilder&>::type
    add(const char* name, std::nullptr_t);

    template <typename T>
    typename std::enable_if<std::is_arithmetic<T>::value && !std::is_lvalue_reference<T>::value, SwitchLinkControlBuilder&>::type
    add(const char* name, T&& value) = delete;

private:
    friend class SwitchLinkClient;
    explicit SwitchLinkControlBuilder(SwitchLinkClient& client) : client_(&client) {}
    SwitchLinkClient* client_;
};


class SwitchLinkFirebaseBuilder {
public:
    SwitchLinkFirebaseBuilder& apiKey(const char* value);
    SwitchLinkFirebaseBuilder& databaseUrl(const char* value);
    SwitchLinkFirebaseBuilder& email(const char* value);
    SwitchLinkFirebaseBuilder& password(const char* value);
    SwitchLinkFirebaseBuilder& client(Client& networkClient);
    SwitchLinkFirebaseBuilder& streamClient(Client& networkClient);

private:
    friend class SwitchLinkClient;
    explicit SwitchLinkFirebaseBuilder(SwitchLinkClient& client) : client_(&client) {}
    SwitchLinkClient* client_;
};

class SwitchLinkClient {
public:
    static const size_t MAX_SENSORS = 16;
    static const size_t MAX_CONTROLS = 16;
    static const size_t MAX_CONTROL_NAME_LENGTH = 31;
    static const size_t MAX_SENSOR_NAME_LENGTH = 31;
    static const size_t FIREBASE_API_KEY_CAPACITY = 128;
    static const size_t FIREBASE_DATABASE_URL_CAPACITY = 256;
    static const size_t FIREBASE_EMAIL_CAPACITY = 128;
    static const size_t FIREBASE_PASSWORD_CAPACITY = 128;

    SwitchLinkClient();
    ~SwitchLinkClient();
    SwitchLinkClient(const SwitchLinkClient&) = delete;
    SwitchLinkClient& operator=(const SwitchLinkClient&) = delete;

    // Set the device root name. This does not connect to Firebase.
    SwitchLinkClient& begin(const char* deviceName);

    // Configure Firebase Realtime Database credentials and the caller-owned network client.
    SwitchLinkFirebaseBuilder firebase();

    // Start the sensor-registration builder.
    SwitchLinkSensorBuilder sensors();
    SwitchLinkControlBuilder controls();

    // Process pending network and Firebase work.
    void loop();

    // Starts asynchronous Firebase authentication and RTDB processing.
    // Returns false only when configuration/backend initialization cannot start.
    bool connect();
    // True after Firebase authentication is ready; connect() itself is non-blocking.
    bool isConnected();
    const char* firebaseError() const;
    bool lastFirebaseConfigurationSucceeded() const;
    bool firebaseConfigurationComplete() const;

    const char* deviceName() const;
    size_t sensorCount() const;
    bool lastSensorRegistrationSucceeded() const;
    bool sensorInfo(size_t index, SwitchLinkSensorInfo& info) const;
    bool readSensor(size_t index, SwitchLinkValue& value) const;
    bool readSensorString(size_t index, char* destination, size_t capacity) const;
    bool _getSensorValueLocal(const char* name, char* destination, size_t capacity) const;
    SwitchLinkSensorValue _getSensorValueLocal(const char* name) const;
    bool _getSensorValueRemote(const char* name, SwitchLinkRemoteValueCallback callback);

    template <typename T>
    typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkSensorValue>::type
    _getSensorValueLocal(const char* name) const;
    bool setSensorStringValue(const char* name, const char* value);

    // Set the current value of a sensor registered with nullptr.
    template <typename T>
    typename std::enable_if<std::is_arithmetic<T>::value, bool>::type
    setSensorValue(const char* name, T value);

    // Read the current value of any registered arithmetic sensor by semantic name.
    // String sensors use readSensorString() with their registry index.

    // Return a proxy whose type is inferred from the destination variable.
    SwitchLinkControlValue getControlValue(const char* name) const;

    // Return a proxy validated against an explicitly requested arithmetic type.
    template <typename T>
    typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkControlValue>::type
    getControlValue(const char* name) const;

    // Apply a device-local control update through its registered variable,
    // callback, or manual-value storage. This does not write to Firebase.
    template <typename T>
    typename std::enable_if<std::is_arithmetic<T>::value, bool>::type
    _setControlValueLocal(const char* name, T value);

    template <typename T>
    typename std::enable_if<std::is_arithmetic<T>::value, bool>::type
    _setControlValueRemote(const char* name, T value);

    size_t controlCount() const;
    bool controlInfo(size_t index, SwitchLinkControlInfo& info) const;
    bool applyControlValue(size_t index, const SwitchLinkValue& value);
    bool lastControlRegistrationSucceeded() const;

private:
    friend class SwitchLinkSensorBuilder;
    friend class SwitchLinkControlBuilder;
    friend class SwitchLinkFirebaseBuilder;
    friend class SwitchLinkFirebaseBackend;

    union CallbackStorage {
        long double alignment;
        void* pointer;
        uint64_t integer;
        uint8_t bytes[32];
    };

    struct ControlEntry {
        SwitchLinkControlInfo info;
        void* reference;
        SwitchLinkValue manualValue;
        SwitchLinkValue initialValue;
        bool usesManualValue;
        bool hasManualValue;
        void (*writeReference)(void*, const SwitchLinkValue&);
        CallbackStorage callback;
        void (*invokeCallback)(void*, const SwitchLinkValue&);
    };

    struct SensorEntry {
        SwitchLinkSensorInfo info;
        const void* reference;
        SwitchLinkValue manualValue;
        char stringValue[64];
        bool usesManualValue;
        bool hasManualValue;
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
    bool addControlEntry(const char* name, SwitchLinkValueType type, void* reference, void (*writer)(void*, const SwitchLinkValue&), void (*invoker)(void*, const SwitchLinkValue&), const SwitchLinkValue& initialValue);
    bool setManualSensorValue(const char* name, SwitchLinkValueType sourceType, const SwitchLinkValue& value);
    bool getSensorValueByName(const char* name, SwitchLinkValue& value, SwitchLinkValueType& type) const;
    bool setControlValueByName(const char* name, SwitchLinkValueType sourceType, const SwitchLinkValue& value);
    bool addStringSensor(const char* name, const char* initialValue);
    static bool convertSensorValue(SwitchLinkValueType sourceType, const SwitchLinkValue& source,
                                   SwitchLinkValueType targetType, SwitchLinkValue& target);
    bool getManualControlValue(const char* name, SwitchLinkValue& value, SwitchLinkValueType& type) const;
    bool controlInitialValue(size_t index, SwitchLinkValue& value) const;
    bool requestRemoteControlWrite(const char* name, SwitchLinkValueType type, const SwitchLinkValue& value);
    bool setFirebaseString(char* destination, size_t capacity, const char* value, uint8_t fieldMask);
    void setFirebaseNetworkClient(Client& networkClient);
    void setFirebaseStreamClient(Client& networkClient);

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
    char firebaseApiKey_[FIREBASE_API_KEY_CAPACITY];
    char firebaseDatabaseUrl_[FIREBASE_DATABASE_URL_CAPACITY];
    char firebaseEmail_[FIREBASE_EMAIL_CAPACITY];
    char firebasePassword_[FIREBASE_PASSWORD_CAPACITY];
    Client* firebaseNetworkClient_;
    Client* firebaseStreamClient_;
    SwitchLinkFirebaseBackend* firebaseBackend_;
    uint8_t firebaseConfigMask_;
    bool lastFirebaseConfigurationSucceeded_;
};

#include "detail/SwitchLinkClient.tpp"
