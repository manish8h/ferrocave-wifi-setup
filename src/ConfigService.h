#pragma once

#include "ConfigStore.h"

namespace FerroCave {

enum class CommitResult {
    Success,
    NotReady,
    InvalidCandidate,
    StaleConfiguration,
    UnsafeStorage,
    VerificationFailed
};

class ConfigService {

public:

    explicit ConfigService(
        const char* storageNamespace = "fcconfig"
    );

    bool begin();
    bool ready() const;

    String ssid() const;
    String wifiPassword() const;
    String hostname() const;
    String adminPassword() const;

    uint32_t generation() const;
    char activeSlot() const;

    bool snapshot(DeviceConfig& candidate) const;

    static bool validateFields(
        const DeviceConfig& candidate
    );

    CommitResult commit(
        const DeviceConfig& candidate
    );

private:

    ConfigStore store;
    const bool guarded;

    DeviceConfig config{};
    bool initialized = false;
    char selectedSlot = '\0';

    void invalidate();

};

}
