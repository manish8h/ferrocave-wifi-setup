#include "ConfigMigration.h"
#include "ConfigStore.h"

#include <Arduino.h>
#include <nvs.h>
#include <string.h>

namespace FerroCave {

namespace {

enum class StorageState {

    Empty,
    Occupied,
    Error
};


StorageState inspectStorage() {

    nvs_handle_t handle;

    esp_err_t result = nvs_open(
        "fcconfig",
        NVS_READONLY,
        &handle
    );

    if (result == ESP_ERR_NVS_NOT_FOUND) {
        return StorageState::Empty;
    }

    if (result != ESP_OK) {
        return StorageState::Error;
    }

    size_t sizeA = 0;
    size_t sizeB = 0;

    esp_err_t a = nvs_get_blob(
        handle, "slotA", nullptr, &sizeA
    );

    esp_err_t b = nvs_get_blob(
        handle, "slotB", nullptr, &sizeB
    );

    nvs_close(handle);

    if (a == ESP_ERR_NVS_NOT_FOUND &&
        b == ESP_ERR_NVS_NOT_FOUND) {

        return StorageState::Empty;
    }

    if ((a == ESP_OK ||
         a == ESP_ERR_NVS_NOT_FOUND) &&

        (b == ESP_OK ||
         b == ESP_ERR_NVS_NOT_FOUND)) {

        return StorageState::Occupied;
    }

    return StorageState::Error;
}



bool legacyMigrationAllowed() {

    nvs_handle_t handle;

    esp_err_t result = nvs_open(
        "fcstate",
        NVS_READONLY,
        &handle
    );

    if (result == ESP_ERR_NVS_NOT_FOUND) {
        return true;
    }

    if (result != ESP_OK) {
        return false;
    }

    uint8_t blocked = 0;

    result = nvs_get_u8(
        handle,
        "noLegacy",
        &blocked
    );

    nvs_close(handle);

    if (result == ESP_ERR_NVS_NOT_FOUND) {
        return true;
    }

    if (result != ESP_OK) {
        return false;
    }

    return blocked == 0;
}

bool readLegacy(DeviceConfig& config) {

    nvs_handle_t handle;

    if (nvs_open(
            "fcwifi",
            NVS_READONLY,
            &handle
        ) != ESP_OK) {

        return false;
    }

    ConfigStore::initialize(config);

    size_t ssidSize =
        sizeof(config.ssid);

    size_t wifiSize =
        sizeof(config.wifiPassword);

    size_t hostnameSize =
        sizeof(config.hostname);

    size_t adminSize =
        sizeof(config.adminPassword);

    bool loaded =

        nvs_get_str(
            handle,
            "ssid",
            config.ssid,
            &ssidSize
        ) == ESP_OK &&

        nvs_get_str(
            handle,
            "password",
            config.wifiPassword,
            &wifiSize
        ) == ESP_OK &&

        nvs_get_str(
            handle,
            "device",
            config.hostname,
            &hostnameSize
        ) == ESP_OK &&

        nvs_get_str(
            handle,
            "adminPass",
            config.adminPassword,
            &adminSize
        ) == ESP_OK;

    nvs_close(handle);

    if (!loaded) {
        return false;
    }

    size_t ssidLength =
        strlen(config.ssid);

    size_t wifiLength =
        strlen(config.wifiPassword);

    size_t hostnameLength =
        strlen(config.hostname);

    size_t adminLength =
        strlen(config.adminPassword);

    if (ssidLength == 0 ||
        ssidLength > 32 ||

        wifiLength > 64 ||

        (wifiLength != 0 &&
         wifiLength < 8) ||

        hostnameLength == 0 ||
        hostnameLength > 32 ||

        adminLength < 12 ||
        adminLength > 64) {

        return false;
    }

    ConfigStore::seal(config);

    return ConfigStore::validate(config);
}


bool sameConfiguration(
    const DeviceConfig& a,
    const DeviceConfig& b
) {

    return

        strcmp(
            a.ssid,
            b.ssid
        ) == 0 &&

        strcmp(
            a.wifiPassword,
            b.wifiPassword
        ) == 0 &&

        strcmp(
            a.hostname,
            b.hostname
        ) == 0 &&

        strcmp(
            a.adminPassword,
            b.adminPassword
        ) == 0;
}

}


bool ConfigMigration::run() {

    if (!legacyMigrationAllowed()) {

        Serial.println(
            "[MIGRATION] Legacy migration blocked."
        );

        return false;
    }


    Serial.println();
    Serial.println(
        "[MIGRATION] Checking legacy configuration."
    );

    DeviceConfig legacy{};

    if (!readLegacy(legacy)) {

        Serial.println(
            "[MIGRATION] Legacy configuration missing or invalid."
        );

        Serial.println(
            "[MIGRATION] No configuration changes made."
        );

        return false;
    }

    Serial.println(
        "[MIGRATION] Legacy configuration validated."
    );

    ConfigStore store("fcconfig");

    StorageState state = inspectStorage();

    if (state == StorageState::Error) {

        Serial.println(
            "[MIGRATION] Storage inspection failed."
        );

        return false;
    }

    DeviceConfig existing{};

    char activeSlot = '\0';

    if (state == StorageState::Occupied) {

        if (!store.load(existing, &activeSlot)) {

            Serial.println(
                "[MIGRATION] Existing records are invalid."
            );

            Serial.println(
                "[MIGRATION] Refusing to overwrite storage."
            );

            return false;
        }

        if (!sameConfiguration(existing, legacy)) {

            Serial.println(
                "[MIGRATION] Legacy and new configuration differ."
            );

            Serial.println(
                "[MIGRATION] Existing records preserved."
            );

            return false;
        }

        Serial.println(
            "[MIGRATION] Configuration already migrated."
        );

        Serial.printf(
            "[MIGRATION] Active slot: %c\n",
            activeSlot
        );

        Serial.printf(
            "[MIGRATION] Generation: %lu\n",
            (unsigned long)existing.generation
        );

        return true;
    }

    Serial.println(
        "[MIGRATION] New configuration storage is empty."
    );

    if (!store.save(legacy)) {

        Serial.println(
            "[MIGRATION] Configuration write failed."
        );

        return false;
    }

    DeviceConfig verified{};

    if (!store.load(verified, &activeSlot) ||

        !sameConfiguration(
            verified,
            legacy
        )) {

        Serial.println(
            "[MIGRATION] Configuration verification failed."
        );

        return false;
    }

    Serial.println(
        "[MIGRATION] Configuration saved and verified."
    );

    Serial.printf(
        "[MIGRATION] Active slot: %c\n",
        activeSlot
    );

    Serial.printf(
        "[MIGRATION] Generation: %lu\n",
        (unsigned long)verified.generation
    );

    Serial.println(
        "[MIGRATION] Legacy configuration preserved."
    );

    Serial.println(
        "[MIGRATION] Permanent device identity unchanged."
    );

    Serial.println(
        "[MIGRATION] Migration completed successfully."
    );

    return true;
}

}
