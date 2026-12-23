#include "ConfigService.h"

#include <string.h>

namespace FerroCave {

bool ConfigService::begin() {

    initialized = false;
    selectedSlot = '\0';

    memset(&config, 0, sizeof(config));

    ConfigStore store("fcconfig");

    ConfigStatus status = store.inspect(
        config,
        &selectedSlot
    );

    if (status != ConfigStatus::Valid) {

        Serial.printf(
            "[CONFIG SERVICE] Unsafe storage status: %d\n",
            static_cast<int>(status)
        );

        memset(&config, 0, sizeof(config));
        selectedSlot = '\0';

        return false;
    }

    size_t ssidLength = strlen(config.ssid);
    size_t wifiLength = strlen(config.wifiPassword);
    size_t hostLength = strlen(config.hostname);
    size_t adminLength = strlen(config.adminPassword);

    if (ssidLength == 0 ||
        ssidLength > 32 ||
        wifiLength > 64 ||
        (wifiLength != 0 && wifiLength < 8) ||
        hostLength == 0 ||
        hostLength > 32 ||
        adminLength < 12 ||
        adminLength > 64) {

        Serial.println(
            "[CONFIG SERVICE] Invalid configuration fields."
        );

        memset(&config, 0, sizeof(config));
        selectedSlot = '\0';

        return false;
    }

    initialized = true;

    Serial.println(
        "[CONFIG SERVICE] Configuration loaded."
    );

    Serial.println(
        "[CONFIG SERVICE] Source: fcconfig"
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
