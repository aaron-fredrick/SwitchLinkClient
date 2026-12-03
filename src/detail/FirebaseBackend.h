#pragma once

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
                              const char* apiKey, const char* databaseUrl,
                              const char* email, const char* password);
    void begin();
    void loop();
    bool ready() const;

private:
    static const uint32_t UPDATE_INTERVAL_MS = 1000;

    SwitchLinkClient& owner_;
    AsyncClientClass asyncClient_;
    UserAuth auth_;
    FirebaseApp app_;
    RealtimeDatabase database_;
    AsyncResult sensorResults_[SwitchLinkClient::MAX_SENSORS];
    AsyncResult controlResults_[SwitchLinkClient::MAX_CONTROLS];
    bool sensorPending_[SwitchLinkClient::MAX_SENSORS];
    bool controlPending_[SwitchLinkClient::MAX_CONTROLS];
    uint32_t lastUpdateMs_;
    bool started_;

    void processSensorResults();
    void processControlResults();
    void publishSensor(size_t index);
    void pollControl(size_t index);
    void handleControlResult(size_t index, RealtimeDatabaseResult& result);
    bool decodeControlValue(SwitchLinkValueType targetType,
                            RealtimeDatabaseResult& result,
                            SwitchLinkValue& output) const;
    void finishSensor(size_t index);
    void finishControl(size_t index);
};
