#pragma once

#ifdef ARDUINO
#ifndef ENABLE_USER_AUTH
#define ENABLE_USER_AUTH
#endif
#ifndef ENABLE_DATABASE
#define ENABLE_DATABASE
#endif
#include <FirebaseClient.h>
#include "../SwitchLinkClient.h"

class SwitchLinkFirebaseBackend {
public:
    SwitchLinkFirebaseBackend(SwitchLinkClient& owner, Client& networkClient,
                              Client* streamClient, const char* apiKey, const char* databaseUrl,
                              const char* email, const char* password);
    void begin();
    void loop();
    bool ready();
    const char* lastError() const;
    bool requestSensorRead(const char* name, SwitchLinkRemoteValueCallback callback);
    bool requestControlWrite(const char* name, SwitchLinkValueType type, const SwitchLinkValue& value);

private:
    static const uint32_t UPDATE_INTERVAL_MS = 1000;

    SwitchLinkClient& owner_;
    AsyncClientClass asyncClient_;
    AsyncClientClass streamAsyncClient_;
    AsyncResult streamResult_;
    bool useSSE_;
    bool streamStarted_;
    UserAuth auth_;
    FirebaseApp app_;
    RealtimeDatabase database_;
    String databaseUrl_;
    AsyncResult authResult_;
    AsyncResult remoteResult_;
    bool remotePending_;
    uint8_t remoteOperation_;
    SwitchLinkValueType remoteType_;
    SwitchLinkRemoteValueCallback remoteCallback_;
    AsyncResult sensorResults_[SwitchLinkClient::MAX_SENSORS];
    AsyncResult controlResults_[SwitchLinkClient::MAX_CONTROLS];
    bool sensorPending_[SwitchLinkClient::MAX_SENSORS];
    bool controlPending_[SwitchLinkClient::MAX_CONTROLS];
    bool controlWritePending_[SwitchLinkClient::MAX_CONTROLS];
    SwitchLinkValue lastControlValues_[SwitchLinkClient::MAX_CONTROLS];
    bool hasLastControlValue_[SwitchLinkClient::MAX_CONTROLS];
    uint32_t lastUpdateMs_;
    bool started_;
    char lastError_[128];

    void processRemoteResult();
    void processSensorResults();
    void processStreamResult();
    void processControlResults();
    void publishSensor(size_t index);
    void pollControl(size_t index);
    bool initialiseControl(size_t index);
    void handleControlResult(size_t index, RealtimeDatabaseResult& result);
    bool decodeControlValue(SwitchLinkValueType targetType,
                            RealtimeDatabaseResult& result,
                            SwitchLinkValue& output) const;
    void finishSensor(size_t index);
    void finishControl(size_t index);
    void captureError(AsyncResult& result);
};
#else
// Host-side stub keeps the portable registry/native tests independent of Arduino
// and FirebaseClient. It is never used by an Arduino firmware build.
class SwitchLinkFirebaseBackend {
public:
    SwitchLinkFirebaseBackend(SwitchLinkClient&, Client&, Client*, const char*, const char*,
                              const char*, const char*) {}
    void begin() {}
    void loop() {}
    bool ready() { return false; }
    const char* lastError() const { return "Firebase backend is unavailable in native host builds"; }
    bool requestSensorRead(const char*, SwitchLinkRemoteValueCallback) { return false; }
    bool requestControlWrite(const char*, SwitchLinkValueType, const SwitchLinkValue&) { return false; }
};
#endif
