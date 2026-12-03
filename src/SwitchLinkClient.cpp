#include "SwitchLinkClient.h"

SwitchLinkClient& SwitchLinkClient::begin(const char* deviceName) {
    deviceName_ = deviceName;
    return *this;
}

void SwitchLinkClient::loop() {
    // Runtime processing will be implemented with the Firebase backend.
}

bool SwitchLinkClient::connect() {
    return deviceName_ != nullptr && deviceName_[0] != '\0';
}
