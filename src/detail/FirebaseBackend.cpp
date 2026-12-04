#ifdef ARDUINO
#include "FirebaseBackend.h"

#include <errno.h>
#include <float.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

SwitchLinkFirebaseBackend::SwitchLinkFirebaseBackend(
    SwitchLinkClient& owner, Client& networkClient, Client* streamClient, const char* apiKey,
    const char* databaseUrl, const char* email, const char* password)
    : owner_(owner),
      asyncClient_(networkClient),
      streamAsyncClient_(streamClient ? *streamClient : networkClient),
      useSSE_(streamClient != 0),
      streamStarted_(false),
      auth_(apiKey, email, password),
      databaseUrl_(databaseUrl),
      lastUpdateMs_(0),
      started_(false),
      remotePending_(false),
      remoteOperation_(0),
      remoteType_(SwitchLinkValueType::Boolean),
      remoteCallback_(0) {
    lastError_[0] = '\0';
    memset(sensorPending_, 0, sizeof(sensorPending_));
    memset(controlPending_, 0, sizeof(controlPending_));
    memset(controlWritePending_, 0, sizeof(controlWritePending_));
    memset(hasLastControlValue_, 0, sizeof(hasLastControlValue_));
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

    processRemoteResult();
    processSensorResults();
    processControlResults();

    if (!app_.ready()) return;

    // SSE is optional. The normal request client remains responsible for
    // telemetry writes and initial control reads/default creation.
    if (useSSE_ && !streamStarted_) {
        const String streamPath = String("/") + owner_.deviceName() + "/data";
        streamAsyncClient_.setSSEFilters("get,put,patch,keep-alive,cancel,auth_revoked");
        database_.get(streamAsyncClient_, streamPath, streamResult_, true);
        streamStarted_ = true;
    }
    if (useSSE_) processStreamResult();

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


bool SwitchLinkFirebaseBackend::requestSensorRead(const char* name, SwitchLinkRemoteValueCallback callback) {
    if (!ready() || remotePending_ || name == 0 || callback == 0) return false;
    SwitchLinkSensorInfo info;
    bool found = false;
    for (size_t i = 0; i < owner_.sensorCount(); ++i) {
        if (owner_.sensorInfo(i, info) && strcmp(info.name, name) == 0) { found = true; break; }
    }
    if (!found) return false;
    const String path = String("/") + owner_.deviceName() + "/data/" + info.firebaseKey;
    remoteType_ = info.type;
    remoteCallback_ = callback;
    remoteOperation_ = 1;
    database_.get(asyncClient_, path, remoteResult_);
    remotePending_ = true;
    return true;
}

bool SwitchLinkFirebaseBackend::requestControlWrite(const char* name, SwitchLinkValueType type, const SwitchLinkValue& value) {
    if (!ready() || remotePending_ || name == 0) return false;
    SwitchLinkControlInfo info;
    bool found = false;
    for (size_t i = 0; i < owner_.controlCount(); ++i) {
        if (owner_.controlInfo(i, info) && strcmp(info.name, name) == 0) { found = true; break; }
    }
    if (!found || info.type != type) return false;
    const String path = String("/") + owner_.deviceName() + "/data/" + info.firebaseKey;
    switch (type) {
        case SwitchLinkValueType::Boolean: database_.set<bool>(asyncClient_, path, value.booleanValue, remoteResult_); break;
        case SwitchLinkValueType::Int8: database_.set<int8_t>(asyncClient_, path, value.int8Value, remoteResult_); break;
        case SwitchLinkValueType::UInt8: database_.set<uint8_t>(asyncClient_, path, value.uint8Value, remoteResult_); break;
        case SwitchLinkValueType::Int16: database_.set<int16_t>(asyncClient_, path, value.int16Value, remoteResult_); break;
        case SwitchLinkValueType::UInt16: database_.set<uint16_t>(asyncClient_, path, value.uint16Value, remoteResult_); break;
        case SwitchLinkValueType::Int32: database_.set<int32_t>(asyncClient_, path, value.int32Value, remoteResult_); break;
        case SwitchLinkValueType::UInt32: database_.set<uint32_t>(asyncClient_, path, value.uint32Value, remoteResult_); break;
        case SwitchLinkValueType::Int64: database_.set<int64_t>(asyncClient_, path, value.int64Value, remoteResult_); break;
        case SwitchLinkValueType::UInt64: database_.set<uint64_t>(asyncClient_, path, value.uint64Value, remoteResult_); break;
        case SwitchLinkValueType::Float: database_.set<float>(asyncClient_, path, value.floatValue, remoteResult_); break;
        case SwitchLinkValueType::Double: database_.set<double>(asyncClient_, path, value.doubleValue, remoteResult_); break;
        default: return false;
    }
    remoteType_ = type;
    remoteCallback_ = 0;
    remoteOperation_ = 2;
    remotePending_ = true;
    return true;
}

void SwitchLinkFirebaseBackend::processRemoteResult() {
    if (!remotePending_) return;
    if (remoteResult_.isError()) {
        captureError(remoteResult_);
        if (remoteCallback_ != 0) {
            SwitchLinkRemoteValue failed;
            failed.type = remoteType_;
            remoteCallback_(failed);
        }
        remoteResult_.clear();
        remotePending_ = false;
        remoteOperation_ = 0;
        remoteCallback_ = 0;
        return;
    }
    if (remoteResult_.available() == 0) return;
    if (remoteOperation_ == 1 && remoteCallback_ != 0) {
        RealtimeDatabaseResult& result = remoteResult_.to<RealtimeDatabaseResult>();
        SwitchLinkRemoteValue output;
        output.type = remoteType_;
        if (remoteType_ == SwitchLinkValueType::StringValue) {
            if (result.type() == realtime_database_data_type_string) {
                String payload = result.data();
                const char* raw = payload.c_str();
                size_t length = strlen(raw);
                if (length > sizeof(output.text) - 1) length = sizeof(output.text) - 1;
                memcpy(output.text, raw, length);
                output.text[length] = '\0';
                output.success = true;
            }
        } else {
            output.success = decodeControlValue(remoteType_, result, output.value);
        }
        remoteCallback_(output);
    }
    remoteResult_.clear();
    remotePending_ = false;
    remoteOperation_ = 0;
    remoteCallback_ = 0;
}

void SwitchLinkFirebaseBackend::processStreamResult() {
    if (streamResult_.isError()) {
        captureError(streamResult_);
        streamResult_.clear();
        streamStarted_ = false;
        return;
    }
    if (streamResult_.available() == 0) return;

    RealtimeDatabaseResult& event = streamResult_.to<RealtimeDatabaseResult>();
    if (!event.isStream()) return;

    const String eventName = event.event();
    if (eventName == "cancel" || eventName == "auth_revoked") {
        streamResult_.clear();
        streamStarted_ = false;
        return;
    }
    if (eventName != "put" && eventName != "patch" && eventName != "get") return;

    // RTDB sends the initial stream snapshot at the subscribed root. Control
    // values are bootstrapped through the regular GET path; subsequent leaf
    // events are dispatched directly. Root-level JSON patches are deliberately
    // ignored rather than mis-decoded as a scalar.
    String path = event.dataPath();
    if (path.length() == 0 || path == "/") return;
    while (path.startsWith("/")) path.remove(0, 1);
    if (!path.startsWith("r_")) return;

    for (size_t i = 0; i < owner_.controlCount(); ++i) {
        SwitchLinkControlInfo info;
        if (!owner_.controlInfo(i, info) || path != info.firebaseKey) continue;
        handleControlResult(i, event);
        break;
    }
}

void SwitchLinkFirebaseBackend::publishSensor(size_t index) {
    SwitchLinkSensorInfo info;
    SwitchLinkValue value;
    if (!owner_.sensorInfo(index, info) || !owner_.readSensor(index, value)) return;

    const String path = String("/") + owner_.deviceName() + "/data/" + info.firebaseKey;
    if (info.type == SwitchLinkValueType::StringValue) {
        char textValue[64];
        if (!owner_.readSensorString(index, textValue, sizeof(textValue))) return;
        database_.set<String>(asyncClient_, path, String(textValue), sensorResults_[index]);
        sensorPending_[index] = true;
        return;
    }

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
    controlWritePending_[index] = false;
    controlPending_[index] = true;
}

bool SwitchLinkFirebaseBackend::initialiseControl(size_t index) {
    SwitchLinkControlInfo info;
    SwitchLinkValue value;
    if (!owner_.controlInfo(index, info) || !owner_.controlInitialValue(index, value)) return false;

    const String path = String("/") + owner_.deviceName() + "/data/" + info.firebaseKey;
    switch (info.type) {
        case SwitchLinkValueType::Boolean:
            database_.set<bool>(asyncClient_, path, value.booleanValue, controlResults_[index]); break;
        case SwitchLinkValueType::Int8:
            database_.set<int8_t>(asyncClient_, path, value.int8Value, controlResults_[index]); break;
        case SwitchLinkValueType::UInt8:
            database_.set<uint8_t>(asyncClient_, path, value.uint8Value, controlResults_[index]); break;
        case SwitchLinkValueType::Int16:
            database_.set<int16_t>(asyncClient_, path, value.int16Value, controlResults_[index]); break;
        case SwitchLinkValueType::UInt16:
            database_.set<uint16_t>(asyncClient_, path, value.uint16Value, controlResults_[index]); break;
        case SwitchLinkValueType::Int32:
            database_.set<int32_t>(asyncClient_, path, value.int32Value, controlResults_[index]); break;
        case SwitchLinkValueType::UInt32:
            database_.set<uint32_t>(asyncClient_, path, value.uint32Value, controlResults_[index]); break;
        case SwitchLinkValueType::Int64:
            database_.set<int64_t>(asyncClient_, path, value.int64Value, controlResults_[index]); break;
        case SwitchLinkValueType::UInt64:
            database_.set<uint64_t>(asyncClient_, path, value.uint64Value, controlResults_[index]); break;
        case SwitchLinkValueType::Float:
            database_.set<float>(asyncClient_, path, value.floatValue, controlResults_[index]); break;
        case SwitchLinkValueType::Double:
            database_.set<double>(asyncClient_, path, value.doubleValue, controlResults_[index]); break;
        default:
            return false;
    }
    controlWritePending_[index] = true;
    return true;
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

        if (asyncResult.isError()) {
            captureError(asyncResult);
            finishControl(i);
            continue;
        }

        if (asyncResult.available() == 0) continue;

        if (controlWritePending_[i]) {
            SwitchLinkValue initialValue;
            if (owner_.controlInitialValue(i, initialValue) &&
                owner_.applyControlValue(i, initialValue)) {
                lastControlValues_[i] = initialValue;
                hasLastControlValue_[i] = true;
            }
            finishControl(i);
            continue;
        }

        RealtimeDatabaseResult& result = asyncResult.to<RealtimeDatabaseResult>();
        if (result.type() == realtime_database_data_type_null) {
            // RTDB represents a missing path as null. Only this case is
            // initialised; transport/authentication failures never overwrite data.
            asyncResult.clear();
            if (!initialiseControl(i)) finishControl(i);
            continue;
        }

        handleControlResult(i, result);
        finishControl(i);
    }
}

void SwitchLinkFirebaseBackend::handleControlResult(
    size_t index, RealtimeDatabaseResult& result) {
    SwitchLinkControlInfo info;
    if (!owner_.controlInfo(index, info)) return;

    SwitchLinkValue value;
    if (!decodeControlValue(info.type, result, value)) return;

    // Avoid repeatedly invoking application callbacks when polling returns an
    // unchanged value. The first value is always dispatched.
    if (hasLastControlValue_[index]) {
        bool unchanged = false;
        switch (info.type) {
            case SwitchLinkValueType::Boolean: unchanged = lastControlValues_[index].booleanValue == value.booleanValue; break;
            case SwitchLinkValueType::Int8: unchanged = lastControlValues_[index].int8Value == value.int8Value; break;
            case SwitchLinkValueType::UInt8: unchanged = lastControlValues_[index].uint8Value == value.uint8Value; break;
            case SwitchLinkValueType::Int16: unchanged = lastControlValues_[index].int16Value == value.int16Value; break;
            case SwitchLinkValueType::UInt16: unchanged = lastControlValues_[index].uint16Value == value.uint16Value; break;
            case SwitchLinkValueType::Int32: unchanged = lastControlValues_[index].int32Value == value.int32Value; break;
            case SwitchLinkValueType::UInt32: unchanged = lastControlValues_[index].uint32Value == value.uint32Value; break;
            case SwitchLinkValueType::Int64: unchanged = lastControlValues_[index].int64Value == value.int64Value; break;
            case SwitchLinkValueType::UInt64: unchanged = lastControlValues_[index].uint64Value == value.uint64Value; break;
            case SwitchLinkValueType::Float: unchanged = lastControlValues_[index].floatValue == value.floatValue; break;
            case SwitchLinkValueType::Double: unchanged = lastControlValues_[index].doubleValue == value.doubleValue; break;
        }
        if (unchanged) return;
    }

    // The core registry handles variable writes, callback invocation and manual
    // value storage consistently for both Firebase and native dispatch.
    if (owner_.applyControlValue(index, value)) {
        lastControlValues_[index] = value;
        hasLastControlValue_[index] = true;
    }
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
