#pragma once
#include "ConfigStore.h"
namespace FerroCave {
enum class Boot { Locked, Blank, Ready };
namespace Guard {
Boot recover(bool (*resetRadio)() = nullptr);
bool matches(const DeviceConfig&);
bool write(DeviceConfig next);
bool requestReset();
}
}
