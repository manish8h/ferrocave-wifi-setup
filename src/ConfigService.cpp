#include "Guard.h"
#include "ConfigService.h"

#include <string.h>

namespace FerroCave {

ConfigService::ConfigService(
    const char* storageNamespace
) : store(storageNamespace), guarded(!strcmp(storageNamespace,"fcconfig")) {
}

void ConfigService::invalidate() {

    initialized = false;
    selectedSlot = '\0';

    memset(&config, 0, sizeof(config));
}

bool ConfigService::validateFields(
    const DeviceConfig& candidate
) {

    if (!memchr(candidate.ssid, '\0',
                sizeof(candidate.ssid)) ||

        !memchr(candidate.wifiPassword, '\0',
                sizeof(candidate.wifiPassword)) ||

        !memchr(candidate.hostname, '\0',
                sizeof(candidate.hostname)) ||

        !memchr(candidate.adminPassword, '\0',
                sizeof(candidate.adminPassword))) {

        return false;
    }

    size_t ssidLength = strlen(candidate.ssid);
    size_t wifiLength = strlen(candidate.wifiPassword);
    size_t hostLength = strlen(candidate.hostname);
    size_t adminLength = strlen(candidate.adminPassword);

    if (ssidLength == 0 ||
        ssidLength > 32 ||
        wifiLength > 64 ||
        (wifiLength != 0 && wifiLength < 8) ||
        hostLength == 0 ||
        hostLength > 32 ||
        adminLength < 12 ||
        adminLength > 64) {

        return false;
    }

    // Hostname validation.

    if (candidate.hostname[0] == '-' ||
        candidate.hostname[hostLength - 1] == '-') {

        return false;
    }

    for (size_t i = 0; i < hostLength; i++) {

        char c = candidate.hostname[i];

        bool valid =
            (c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') ||
            c == '-';

        if (!valid) return false;
    }

    return true;
}

bool ConfigService::begin() {

    invalidate();

    ConfigStatus status = store.inspect(
        config,
        &selectedSlot
    );

    if (status != ConfigStatus::Valid ||
        !validateFields(config) || (guarded && !Guard::matches(config))) {

        Serial.println(
            "[CONFIG SERVICE] Configuration rejected."
        );

        invalidate();

        return false;
    }

    initialized = true;

    Serial.println(
        "[CONFIG SERVICE] Configuration loaded."
    );

    Serial.printf(
        "[CONFIG SERVICE] Active slot: %c\n",
        selectedSlot
    );

    Serial.printf(
        "[CONFIG SERVICE] Generation: %lu\n",
        (unsigned long)config.generation
    );

    return true;
}

bool ConfigService::snapshot(
    DeviceConfig& candidate
) const {

    if (!initialized) return false;

    candidate = config;

    return true;
}

CommitResult ConfigService::commit(
    const DeviceConfig& candidate
) {

    if (!initialized) {
        return CommitResult::NotReady;
    }

    if (candidate.magic != CONFIG_MAGIC ||
        candidate.schema != CONFIG_SCHEMA ||
        candidate.recordSize != sizeof(DeviceConfig) ||
        !validateFields(candidate)) {

        return CommitResult::InvalidCandidate;
    }

    if (candidate.generation != config.generation) {

        return CommitResult::StaleConfiguration;
    }

    DeviceConfig current{};
    char currentSlot = '\0';

    ConfigStatus status = store.inspect(
        current,
        &currentSlot
    );

    if (status != ConfigStatus::Valid) {

        invalidate();

        return CommitResult::UnsafeStorage;
    }

    if (currentSlot != selectedSlot ||
        memcmp(&current, &config, sizeof(config)) != 0) {

        invalidate();

        return CommitResult::StaleConfiguration;
    }

    DeviceConfig expected = candidate;

    expected.generation = current.generation + 1U;

    ConfigStore::seal(expected);

    char expectedSlot =
        currentSlot == 'A' ? 'B' : 'A';

    if (!(guarded ? Guard::write(candidate) : store.save(candidate))) {

        // A failed return does not guarantee
        // that persistent storage was unchanged.

        invalidate();

        return CommitResult::VerificationFailed;
    }

    DeviceConfig verified{};
    char verifiedSlot = '\0';

    status = store.inspect(
        verified,
        &verifiedSlot
    );

    if (status != ConfigStatus::Valid ||
        verifiedSlot != expectedSlot ||
        memcmp(&expected, &verified,
               sizeof(expected)) != 0) {

        invalidate();

        return CommitResult::VerificationFailed;
    }

    config = verified;
    selectedSlot = verifiedSlot;
    initialized = true;

    Serial.printf(
        "[CONFIG SERVICE] Commit verified. Slot %c, generation %lu\n",
        selectedSlot,
        (unsigned long)config.generation
    );

    return CommitResult::Success;
}

bool ConfigService::ready() const {
    return initialized;
}

String ConfigService::ssid() const {
    return initialized ? String(config.ssid) : String();
}

String ConfigService::wifiPassword() const {
    return initialized
        ? String(config.wifiPassword) : String();
}

String ConfigService::hostname() const {
    return initialized
        ? String(config.hostname) : String();
}

String ConfigService::adminPassword() const {
    return initialized
        ? String(config.adminPassword) : String();
}

uint32_t ConfigService::generation() const {
    return initialized ? config.generation : 0;
}

char ConfigService::activeSlot() const {
    return initialized ? selectedSlot : '\0';
}

}
