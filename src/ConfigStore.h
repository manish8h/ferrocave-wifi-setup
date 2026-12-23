#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <stdint.h>

namespace FerroCave {

constexpr uint32_t CONFIG_MAGIC = 0x46434346;
constexpr uint16_t CONFIG_SCHEMA = 1;

struct DeviceConfig {

    uint32_t magic;
    uint16_t schema;
    uint16_t recordSize;

    uint32_t generation;

    char ssid[33];
    char wifiPassword[65];
    char hostname[33];
    char adminPassword[65];

    uint32_t crc32;
};

static_assert(
    sizeof(DeviceConfig) == 212,
    "Unexpected configuration record size"
);

class ConfigStore {

public:

    explicit ConfigStore(
        const char* storageNamespace = "fcconfig"
    );

    static void initialize(DeviceConfig& config);

    static bool setString(
        char* destination,
        size_t capacity,
        const String& value
    );

    static uint32_t calculateCRC(
        const DeviceConfig& config
    );

    static void seal(DeviceConfig& config);

    static bool validate(
        const DeviceConfig& config
    );

    bool readRecord(
        const char* key,
        DeviceConfig& config
    );

    bool writeRecord(
        const char* key,
        const DeviceConfig& config
    );

private:

    const char* namespaceName;
};

}
