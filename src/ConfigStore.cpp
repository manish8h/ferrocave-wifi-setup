#include "ConfigStore.h"

#include <stddef.h>
#include <string.h>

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


bool ConfigStore::readRecord(
    const char* key,
    DeviceConfig& config
) {

    Preferences storage;

    if (!storage.begin(namespaceName, true)) {
        return false;
    }

    if (storage.getBytesLength(key) !=
        sizeof(DeviceConfig)) {

        storage.end();
        return false;
    }

    DeviceConfig candidate{};

    size_t received = storage.getBytes(
        key,
        &candidate,
        sizeof(candidate)
    );

    storage.end();

    if (received != sizeof(candidate)) {
        return false;
    }

    if (!validate(candidate)) {
        return false;
    }

    config = candidate;

    return true;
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


bool ConfigStore::load(
    DeviceConfig& config,
    char* activeSlot
) {

    DeviceConfig slotA{};
    DeviceConfig slotB{};

    if (activeSlot) {
        *activeSlot = '\0';
    }

    bool validA = readRecord("slotA", slotA);
    bool validB = readRecord("slotB", slotB);

    if (!validA && !validB) {
        return false;
    }

    bool useB = validB &&
        (!validA ||
         isNewer(
             slotB.generation,
             slotA.generation
         ));

    if (useB) {

        config = slotB;

        if (activeSlot) {
            *activeSlot = 'B';
        }

    } else {

        config = slotA;

        if (activeSlot) {
            *activeSlot = 'A';
        }
    }

    return true;
}


bool ConfigStore::save(
    const DeviceConfig& config
) {

    DeviceConfig current{};
    DeviceConfig candidate = config;

    char activeSlot = '\0';

    bool existing = load(
        current,
        &activeSlot
    );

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
