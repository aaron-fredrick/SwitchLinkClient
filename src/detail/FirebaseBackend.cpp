#ifdef ARDUINO
#include "FirebaseBackend.h"

#include <errno.h>
#include <float.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

SwitchLinkFirebaseBackend::SwitchLinkFirebaseBackend(
    SwitchLinkClient& owner, Client& networkClient, const char* apiKey,
    const char* databaseUrl, const char* email, const char* password)
    : owner_(owner),
      asyncClient_(networkClient),
      auth_(apiKey, email, password),
      databaseUrl_(databaseUrl),
      lastUpdateMs_(0),
      started_(false) {
    lastError_[0] = '\0';
    memset(sensorPending_, 0, sizeof(sensorPending_));
    memset(controlPending_, 0, sizeof(controlPending_));
}

void SwitchLinkFirebaseBackend::begin() {
    if (started_) return;
    initializeApp(asyncClient_, app_, getAuth(auth_), authResult_);
    app_.getApp<RealtimeDatabase>(database_);
    database_.url(databaseUrl_);
    started_ = true;
}

const char* SwitchLinkFirebaseBackend::lastError() const { return lastError_; }

bool SwitchLinkFirebaseBackend::ready() {
    return started_ && app_.ready();
}

void SwitchLinkFirebaseBackend::loop() {
    if (!started_) return;

    // FirebaseClient owns authentication renewal and async network task processing.
    app_.loop();

    if (authResult_.isError()) {
        captureError(authResult_);
        authResult_.clear();
    }

    processSensorResults();
    processControlResults();

    if (!app_.ready()) return;

    const uint32_t now = millis();
    if (static_cast<uint32_t>(now - lastUpdateMs_) < UPDATE_INTERVAL_MS) return;
    lastUpdateMs_ = now;

    for (size_t i = 0; i < owner_.sensorCount(); ++i) {
        if (!sensorPending_[i]) publishSensor(i);
    }
    for (size_t i = 0; i < owner_.controlCount(); ++i) {
        if (!controlPending_[i]) pollControl(i);
    }
}

void SwitchLinkFirebaseBackend::publishSensor(size_t index) {
    SwitchLinkSensorInfo info;
    SwitchLinkValue value;
    if (!owner_.sensorInfo(index, info) || !owner_.readSensor(index, value)) return;

    const String path = String("/") + owner_.deviceName() + "/data/" + info.firebaseKey;
    switch (info.type) {
        case SwitchLinkValueType::Boolean:
            database_.set<bool>(asyncClient_, path, value.booleanValue, sensorResults_[index]);
            break;
        case SwitchLinkValueType::Int8:
            database_.set<int8_t>(asyncClient_, path, value.int8Value, sensorResults_[index]);
            break;
        case SwitchLinkValueType::UInt8:
            database_.set<uint8_t>(asyncClient_, path, value.uint8Value, sensorResults_[index]);
            break;
        case SwitchLinkValueType::Int16:
            database_.set<int16_t>(asyncClient_, path, value.int16Value, sensorResults_[index]);
            break;
        case SwitchLinkValueType::UInt16:
            database_.set<uint16_t>(asyncClient_, path, value.uint16Value, sensorResults_[index]);
            break;
        case SwitchLinkValueType::Int32:
            database_.set<int32_t>(asyncClient_, path, value.int32Value, sensorResults_[index]);
            break;
        case SwitchLinkValueType::UInt32:
            database_.set<uint32_t>(asyncClient_, path, value.uint32Value, sensorResults_[index]);
            break;
        case SwitchLinkValueType::Int64:
            database_.set<int64_t>(asyncClient_, path, value.int64Value, sensorResults_[index]);
            break;
        case SwitchLinkValueType::UInt64:
            database_.set<uint64_t>(asyncClient_, path, value.uint64Value, sensorResults_[index]);
            break;
        case SwitchLinkValueType::Float:
            database_.set<float>(asyncClient_, path, value.floatValue, sensorResults_[index]);
            break;
        case SwitchLinkValueType::Double:
            database_.set<double>(asyncClient_, path, value.doubleValue, sensorResults_[index]);
            break;
        default:
            return;
    }
    sensorPending_[index] = true;
}

void SwitchLinkFirebaseBackend::pollControl(size_t index) {
    SwitchLinkControlInfo info;
    if (!owner_.controlInfo(index, info)) return;
    const String path = String("/") + owner_.deviceName() + "/data/" + info.firebaseKey;
    database_.get(asyncClient_, path, controlResults_[index]);
    controlPending_[index] = true;
}

void SwitchLinkFirebaseBackend::processSensorResults() {
    for (size_t i = 0; i < owner_.sensorCount(); ++i) {
        if (!sensorPending_[i]) continue;
        AsyncResult& result = sensorResults_[i];
        if (result.available() > 0 || result.isError()) {
            if (result.isError()) captureError(result);
            finishSensor(i);
        }
    }
}

void SwitchLinkFirebaseBackend::processControlResults() {
    for (size_t i = 0; i < owner_.controlCount(); ++i) {
        if (!controlPending_[i]) continue;
        AsyncResult& asyncResult = controlResults_[i];
        if (asyncResult.available() > 0) {
            RealtimeDatabaseResult& result = asyncResult.to<RealtimeDatabaseResult>();
            handleControlResult(i, result);
            finishControl(i);
        } else if (asyncResult.isError()) {
            captureError(asyncResult);
            finishControl(i);
        }
    }
}

void SwitchLinkFirebaseBackend::handleControlResult(
    size_t index, RealtimeDatabaseResult& result) {
    SwitchLinkControlInfo info;
    if (!owner_.controlInfo(index, info)) return;

    SwitchLinkValue value;
    if (!decodeControlValue(info.type, result, value)) return;

    // This is the same dispatch path used by native tests: variable, callback or
    // manual-value registrations are all handled by the core registry.
    owner_.applyControlValue(index, value);
}

bool SwitchLinkFirebaseBackend::decodeControlValue(
    SwitchLinkValueType targetType, RealtimeDatabaseResult& result,
    SwitchLinkValue& output) const {
    const realtime_database_data_type sourceType = result.type();
    const String payload = result.data();
    const char* raw = payload.c_str();
    if (!raw || !*raw || sourceType == realtime_database_data_type_null ||
        sourceType == realtime_database_data_type_json ||
        sourceType == realtime_database_data_type_array ||
        sourceType == realtime_database_data_type_string ||
        sourceType == realtime_database_data_type_undefined) {
        return false;
    }

    if (targetType == SwitchLinkValueType::Boolean) {
        if (sourceType != realtime_database_data_type_boolean) return false;
        if (strcmp(raw, "true") == 0) output.booleanValue = true;
        else if (strcmp(raw, "false") == 0) output.booleanValue = false;
        else return false;
        return true;
    }

    if (targetType == SwitchLinkValueType::Float ||
        targetType == SwitchLinkValueType::Double) {
        if (sourceType != realtime_database_data_type_integer &&
            sourceType != realtime_database_data_type_float &&
            sourceType != realtime_database_data_type_double) return false;
        char* end = 0;
        errno = 0;
        const double parsed = strtod(raw, &end);
        if (errno == ERANGE || end == raw || *end != '\0') return false;
        if (targetType == SwitchLinkValueType::Float) {
            if (parsed > FLT_MAX || parsed < -FLT_MAX) return false;
            output.floatValue = static_cast<float>(parsed);
        } else {
            output.doubleValue = parsed;
        }
        return true;
    }

    if (sourceType != realtime_database_data_type_integer) return false;

    char* end = 0;
    errno = 0;
    if (targetType == SwitchLinkValueType::UInt8 ||
        targetType == SwitchLinkValueType::UInt16 ||
        targetType == SwitchLinkValueType::UInt32 ||
        targetType == SwitchLinkValueType::UInt64) {
        if (*raw == '-') return false;
        const unsigned long long parsed = strtoull(raw, &end, 10);
        if (errno == ERANGE || end == raw || *end != '\0') return false;
        switch (targetType) {
            case SwitchLinkValueType::UInt8:
                if (parsed > UINT8_MAX) return false;
                output.uint8Value = static_cast<uint8_t>(parsed); return true;
            case SwitchLinkValueType::UInt16:
                if (parsed > UINT16_MAX) return false;
                output.uint16Value = static_cast<uint16_t>(parsed); return true;
            case SwitchLinkValueType::UInt32:
                if (parsed > UINT32_MAX) return false;
                output.uint32Value = static_cast<uint32_t>(parsed); return true;
            case SwitchLinkValueType::UInt64:
                output.uint64Value = static_cast<uint64_t>(parsed); return true;
            default: return false;
        }
    }

    const long long parsed = strtoll(raw, &end, 10);
    if (errno == ERANGE || end == raw || *end != '\0') return false;
    switch (targetType) {
        case SwitchLinkValueType::Int8:
            if (parsed < INT8_MIN || parsed > INT8_MAX) return false;
            output.int8Value = static_cast<int8_t>(parsed); return true;
        case SwitchLinkValueType::Int16:
            if (parsed < INT16_MIN || parsed > INT16_MAX) return false;
            output.int16Value = static_cast<int16_t>(parsed); return true;
        case SwitchLinkValueType::Int32:
            if (parsed < INT32_MIN || parsed > INT32_MAX) return false;
            output.int32Value = static_cast<int32_t>(parsed); return true;
        case SwitchLinkValueType::Int64:
            output.int64Value = static_cast<int64_t>(parsed); return true;
        default:
            return false;
    }
}

void SwitchLinkFirebaseBackend::finishSensor(size_t index) {
    sensorResults_[index].clear();
    sensorPending_[index] = false;
}

void SwitchLinkFirebaseBackend::finishControl(size_t index) {
    controlResults_[index].clear();
    controlPending_[index] = false;
}

void SwitchLinkFirebaseBackend::captureError(AsyncResult& result) {
    const String message = result.error().message();
    if (message.length() == 0) return;
    strncpy(lastError_, message.c_str(), sizeof(lastError_) - 1);
    lastError_[sizeof(lastError_) - 1] = '\0';
}

#endif // ARDUINO
