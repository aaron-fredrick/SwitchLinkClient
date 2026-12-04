#pragma once

#include <new>

// Template definitions are kept separate from the public declarations.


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
    SwitchLinkValue initialValue;
    SwitchLinkClient::assignValue<ValueT>(value, initialValue);
    client_->addControlEntry(name, SwitchLinkClient::valueType<ValueT>(), &value,
                             &SwitchLinkClient::writeControlReference<ValueT>, 0, initialValue);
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
    SwitchLinkValue initialValue;
    if (client_->addControlEntry(name, SwitchLinkClient::valueType<ValueT>(), 0, 0,
                                 &SwitchLinkClient::invokeControlCallback<ValueT, Callback>, initialValue)) {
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

template <typename T>
typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkSensorBuilder&>::type
SwitchLinkSensorBuilder::add(const char* name, std::nullptr_t) {
    typedef typename std::remove_cv<T>::type ValueT;
    client_->addSensorEntry(name, SwitchLinkClient::valueType<ValueT>(), 0, 0, 0, 0);
    return *this;
}

template <typename T>
typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkControlBuilder&>::type
SwitchLinkControlBuilder::add(const char* name, std::nullptr_t) {
    typedef typename std::remove_cv<T>::type ValueT;
    SwitchLinkValue initialValue;
    client_->addControlEntry(name, SwitchLinkClient::valueType<ValueT>(), 0, 0, 0, initialValue);
    return *this;
}

template <typename T>
typename std::enable_if<std::is_arithmetic<T>::value, bool>::type
SwitchLinkClient::setSensorValue(const char* name, T value) {
    typedef typename std::remove_cv<T>::type ValueT;
    SwitchLinkValue encoded;
    assignValue<ValueT>(value, encoded);
    return setManualSensorValue(name, valueType<ValueT>(), encoded);
}

template <typename T>
typename std::enable_if<std::is_arithmetic<T>::value, bool>::type
SwitchLinkClient::_setControlValueLocal(const char* name, T value) {
    typedef typename std::remove_cv<T>::type ValueT;
    SwitchLinkValue encoded;
    assignValue<ValueT>(value, encoded);
    return setControlValueByName(name, valueType<ValueT>(), encoded);
}

template <typename T>
typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkSensorValue>::type
SwitchLinkClient::_getSensorValueLocal(const char* name) const {
    typedef typename std::remove_cv<T>::type ValueT;
    SwitchLinkValue value;
    SwitchLinkValueType registeredType = SwitchLinkValueType::Boolean;
    const bool found = getSensorValueByName(name, value, registeredType);
    const bool typeMatches = found && registeredType == valueType<ValueT>();
    return SwitchLinkSensorValue(value, registeredType, typeMatches);
}

template <typename T>
SwitchLinkControlValue::operator T() const {
    static_assert(std::is_arithmetic<T>::value,
                  "Numeric value proxies can only be converted to arithmetic types");
    if (!valid_) return T();
    switch (type_) {
        case SwitchLinkValueType::Boolean: return static_cast<T>(value_.booleanValue);
        case SwitchLinkValueType::Int8: return static_cast<T>(value_.int8Value);
        case SwitchLinkValueType::UInt8: return static_cast<T>(value_.uint8Value);
        case SwitchLinkValueType::Int16: return static_cast<T>(value_.int16Value);
        case SwitchLinkValueType::UInt16: return static_cast<T>(value_.uint16Value);
        case SwitchLinkValueType::Int32: return static_cast<T>(value_.int32Value);
        case SwitchLinkValueType::UInt32: return static_cast<T>(value_.uint32Value);
        case SwitchLinkValueType::Int64: return static_cast<T>(value_.int64Value);
        case SwitchLinkValueType::UInt64: return static_cast<T>(value_.uint64Value);
        case SwitchLinkValueType::Float: return static_cast<T>(value_.floatValue);
        case SwitchLinkValueType::Double: return static_cast<T>(value_.doubleValue);
        case SwitchLinkValueType::StringValue: return T();
    }
    return T();
}


template <typename T>
typename std::enable_if<std::is_arithmetic<T>::value, SwitchLinkControlValue>::type
SwitchLinkClient::getControlValue(const char* name) const {
    typedef typename std::remove_cv<T>::type ValueT;
    SwitchLinkValue value;
    SwitchLinkValueType registeredType = SwitchLinkValueType::Boolean;
    const bool found = getManualControlValue(name, value, registeredType);
    const bool typeMatches = found && registeredType == valueType<ValueT>();
    return SwitchLinkControlValue(value, registeredType, typeMatches);
}

template <typename T>
typename std::enable_if<std::is_arithmetic<T>::value, bool>::type
SwitchLinkClient::_setControlValueRemote(const char* name, T value) {
    typedef typename std::remove_cv<T>::type ValueT;
    SwitchLinkValue encoded;
    assignValue<ValueT>(value, encoded);
    return requestRemoteControlWrite(name, valueType<ValueT>(), encoded);
}
