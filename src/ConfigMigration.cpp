#include "ConfigMigration.h"
#include "ConfigService.h"
#include <nvs.h>

namespace FerroCave {
bool ConfigMigration::read(DeviceConfig& c,bool& blank) {
    ConfigStore::initialize(c);
    nvs_handle_t h;
    auto rc=nvs_open("fcwifi",NVS_READONLY,&h);
    blank=rc==ESP_ERR_NVS_NOT_FOUND;
    if (blank || rc!=ESP_OK) return blank;
    unsigned absent=0;
    auto field=[&](const char* key,char* dst,size_t len) {
        auto result=nvs_get_str(h,key,dst,&len);
        if (result==ESP_ERR_NVS_NOT_FOUND) ++absent;
        return result==ESP_OK || result==ESP_ERR_NVS_NOT_FOUND;
    };
    bool ok=field("ssid",c.ssid,sizeof(c.ssid)) &&
        field("password",c.wifiPassword,sizeof(c.wifiPassword)) &&
        field("device",c.hostname,sizeof(c.hostname)) &&
        field("adminPass",c.adminPassword,sizeof(c.adminPassword));
    nvs_close(h);
    blank=ok && absent==4;
    return blank || (ok && !absent && ConfigService::validateFields(c));
}
}
