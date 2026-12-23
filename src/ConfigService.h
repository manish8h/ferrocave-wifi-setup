#pragma once

#include "ConfigStore.h"

namespace FerroCave {

class ConfigService {

public:

    bool begin();

    bool ready() const;

    String ssid() const;
    String wifiPassword() const;
    String hostname() const;
    String adminPassword() const;

    uint32_t generation() const;
    char activeSlot() const;

private:

    DeviceConfig config{};
    bool initialized = false;
    char selectedSlot = '\0';

};

}
