#pragma once

#include <Arduino.h>

class SwitchLinkClient {
public:
    SwitchLinkClient() = default;

    // Configure the SwitchLink device root.
    SwitchLinkClient& begin(const char* deviceName);

    // Process pending network and Firebase work.
    void loop();

    // Establish the Firebase connection after configuration.
    bool connect();

private:
    const char* deviceName_ = nullptr;
};
