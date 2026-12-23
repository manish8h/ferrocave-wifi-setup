#include "ConfigStore.h"

#include <stddef.h>
#include <string.h>
#include <nvs.h>

namespace FerroCave {

ConfigStore::ConfigStore(
    const char* storageNamespace
) : namespaceName(storageNamespace) {
}


void ConfigStore::initialize(
    DeviceConfig& config
) {

    memset(&config, 0, sizeof(config));

    config.magic = CONFIG_MAGIC;
    config.schema = CONFIG_SCHEMA;
    config.recordSize = sizeof(DeviceConfig);
    config.generation = 0;
}


bool ConfigStore::setString(
    char* destination,
    size_t capacity,
    const String& value
) {

    if (!destination ||
        capacity == 0 ||
        value.length() >= capacity) {

        return false;
    }

    memset(destination, 0, capacity);

    memcpy(
        destination,
        value.c_str(),
        value.length()
    );

    return true;
}


uint32_t ConfigStore::calculateCRC(
    const DeviceConfig& config
) {

    const uint8_t* data =
        reinterpret_cast<const uint8_t*>(&config);

    const size_t length =
        offsetof(DeviceConfig, crc32);

    uint32_t crc = 0xFFFFFFFFUL;

    for (size_t i = 0; i < length; i++) {

        crc ^= data[i];

        for (uint8_t bit = 0; bit < 8; bit++) {

            if (crc & 1U) {

                crc =
                    (crc >> 1) ^ 0xEDB88320UL;

            } else {

                crc >>= 1;
            }
        }
    }

    return crc ^ 0xFFFFFFFFUL;
}


void ConfigStore::seal(
    DeviceConfig& config
) {

    config.crc32 = calculateCRC(config);
}


bool ConfigStore::validate(
    const DeviceConfig& config
) {

    if (config.magic != CONFIG_MAGIC) {
        return false;
    }

    if (config.schema != CONFIG_SCHEMA) {
        return false;
    }

    if (config.recordSize != sizeof(DeviceConfig)) {
        return false;
    }

    if (!memchr(config.ssid, '\0',
                sizeof(config.ssid))) {
        return false;
    }

    if (!memchr(config.wifiPassword, '\0',
                sizeof(config.wifiPassword))) {
        return false;
    }

    if (!memchr(config.hostname, '\0',
                sizeof(config.hostname))) {
        return false;
    }

    if (!memchr(config.adminPassword, '\0',
                sizeof(config.adminPassword))) {
        return false;
    }

    return config.crc32 == calculateCRC(config);
}



RecordStatus ConfigStore::inspectRecord(
    const char* key,
    DeviceConfig& config
) {
    nvs_handle_t handle;

    esp_err_t result = nvs_open(
        namespaceName,
        NVS_READONLY,
        &handle
    );

    if (result == ESP_ERR_NVS_NOT_FOUND) {
        return RecordStatus::Missing;
    }

    if (result != ESP_OK) {
        return RecordStatus::StorageError;
    }

    size_t length = 0;

    result = nvs_get_blob(
        handle, key, nullptr, &length
    );

    if (result != ESP_OK) {

        nvs_close(handle);

        return result == ESP_ERR_NVS_NOT_FOUND
            ? RecordStatus::Missing
            : RecordStatus::StorageError;
    }

    // Preserve unknown record formats.
    if (length != sizeof(DeviceConfig)) {

        nvs_close(handle);

        return RecordStatus::Unsupported;
    }

    DeviceConfig candidate{};

    result = nvs_get_blob(
        handle,
        key,
        &candidate,
        &length
    );

    nvs_close(handle);

    if (result != ESP_OK ||
        length != sizeof(candidate)) {

        return RecordStatus::StorageError;
    }

    if (candidate.magic == CONFIG_MAGIC &&
        candidate.schema != CONFIG_SCHEMA) {

        return RecordStatus::Unsupported;
    }

    if (!validate(candidate)) {
        return RecordStatus::Corrupted;
    }

    config = candidate;

    return RecordStatus::Valid;
}


bool ConfigStore::readRecord(
    const char* key,
    DeviceConfig& config
) {

    return inspectRecord(key, config) ==
        RecordStatus::Valid;
}


bool ConfigStore::writeRecord(
    const char* key,
    const DeviceConfig& config
) {

    if (!validate(config)) {
        return false;
    }

    Preferences storage;

    if (!storage.begin(namespaceName, false)) {
        return false;
    }

    size_t written = storage.putBytes(
        key,
        &config,
        sizeof(config)
    );

    storage.end();

    if (written != sizeof(config)) {
        return false;
    }

    DeviceConfig verified{};

    if (!readRecord(key, verified)) {
        return false;
    }

    return memcmp(
        &config,
        &verified,
        sizeof(config)
    ) == 0;
}


// V3.7.4b - Dual-slot storage

bool ConfigStore::isNewer(
    uint32_t candidate,
    uint32_t reference
) {

    uint32_t difference = candidate - reference;

    return difference != 0 &&
           difference < 0x80000000UL;
}



ConfigStatus ConfigStore::inspect(
    DeviceConfig& config,
    char* activeSlot
) {

    DeviceConfig a{};
    DeviceConfig b{};

    if (activeSlot) {
        *activeSlot = '\0';
    }

    RecordStatus statusA =
        inspectRecord("slotA", a);

    RecordStatus statusB =
        inspectRecord("slotB", b);

    if (statusA == RecordStatus::StorageError ||
        statusB == RecordStatus::StorageError) {

        return ConfigStatus::StorageError;
    }

    if (statusA == RecordStatus::Unsupported ||
        statusB == RecordStatus::Unsupported) {

        return ConfigStatus::Unsupported;
    }

    bool validA = statusA == RecordStatus::Valid;
    bool validB = statusB == RecordStatus::Valid;

    if (!validA && !validB) {

        if (statusA == RecordStatus::Missing &&
            statusB == RecordStatus::Missing) {

            return ConfigStatus::Empty;
        }

        return ConfigStatus::Corrupted;
    }

    if (validA && validB) {

        uint32_t difference =
            a.generation - b.generation;

        if (difference == 0x80000000UL) {
            return ConfigStatus::Conflict;
        }

        if (difference == 0 &&
            memcmp(&a, &b, sizeof(a)) != 0) {

            return ConfigStatus::Conflict;
        }
    }

    bool useB = validB &&
        (!validA ||
         isNewer(b.generation, a.generation));

    config = useB ? b : a;

    if (activeSlot) {
        *activeSlot = useB ? 'B' : 'A';
    }

    if (statusA == RecordStatus::Corrupted ||
        statusB == RecordStatus::Corrupted) {

        return ConfigStatus::Recoverable;
    }

    return ConfigStatus::Valid;
}


bool ConfigStore::load(
    DeviceConfig& config,
    char* activeSlot
) {

    ConfigStatus status =
        inspect(config, activeSlot);

    return status == ConfigStatus::Valid ||
           status == ConfigStatus::Recoverable;
}


bool ConfigStore::save(
    const DeviceConfig& config
) {

    DeviceConfig current{};
    DeviceConfig candidate = config;

    char activeSlot = '\0';

    ConfigStatus status = inspect(
        current,
        &activeSlot
    );

    if (status != ConfigStatus::Empty &&
        status != ConfigStatus::Valid &&
        status != ConfigStatus::Recoverable) {

        Serial.println(
            "[CONFIG] Unsafe storage state. Write blocked."
        );

        return false;
    }

    bool existing =
        status != ConfigStatus::Empty;

    candidate.generation = existing
        ? current.generation + 1U
        : 1U;

    seal(candidate);

    if (!validate(candidate)) {
        return false;
    }

    const char* target =
        activeSlot == 'A'
        ? "slotB"
        : "slotA";

    if (!writeRecord(target, candidate)) {
        return false;
    }

    DeviceConfig verified{};

    char verifiedSlot = '\0';

    if (!load(verified, &verifiedSlot)) {
        return false;
    }

    return verifiedSlot == target[4] &&
           memcmp(
               &candidate,
               &verified,
               sizeof(candidate)
           ) == 0;
}

}
