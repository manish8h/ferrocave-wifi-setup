#include "Guard.h"
#include "ConfigService.h"
#include "ConfigMigration.h"
#include <nvs.h>

namespace FerroCave { namespace Guard {
namespace {
// One committed NVS operation per boundary. Missing and I/O errors are distinct.
struct Space {
    nvs_handle_t h{};
    bool ok;
    explicit Space(const char* name): ok(nvs_open(name,NVS_READWRITE,&h)==ESP_OK) {}
    ~Space() { if (ok) nvs_close(h); }
    bool get(const char* key, uint32_t& value, bool& missing) {
        if (!ok) return false;
        auto rc=nvs_get_u32(h,key,&value);
        missing=rc==ESP_ERR_NVS_NOT_FOUND;
        return missing || rc==ESP_OK;
    }
    bool put(const char* key,uint32_t value) {
        uint32_t check=0;
        return ok && nvs_set_u32(h,key,value)==ESP_OK && nvs_commit(h)==ESP_OK &&
            nvs_get_u32(h,key,&check)==ESP_OK && check==value;
    }
    bool clear() {
        return ok && nvs_erase_all(h)==ESP_OK && nvs_commit(h)==ESP_OK;
    }
};
bool marker(Space& s,bool& missing) {
    uint8_t v=0;
    if (!s.ok) return false;
    auto rc=nvs_get_u8(s.h,"noLegacy",&v);
    missing=rc==ESP_ERR_NVS_NOT_FOUND;
    return missing || (rc==ESP_OK && v==1);
}
bool sealLegacy(Space& s) {
    bool missing;
    return s.ok && nvs_set_u8(s.h,"noLegacy",1)==ESP_OK &&
        nvs_commit(s.h)==ESP_OK && marker(s,missing) && !missing;
}
bool idle(Space& s) {
    uint32_t reset=0; bool missing;
    return s.get("reset",reset,missing) && reset==0;
}
bool protectedAt(Space& s,uint32_t generation) {
    bool missing;
    uint32_t floor=0;
    return idle(s) && marker(s,missing) && !missing &&
        s.get("floor",floor,missing) && !missing && floor==generation;
}
bool erasePending(Space& s) {
    auto rc=nvs_erase_key(s.h,"pending");
    size_t len=0;
    return (rc==ESP_OK || rc==ESP_ERR_NVS_NOT_FOUND) &&
        nvs_commit(s.h)==ESP_OK &&
        nvs_get_blob(s.h,"pending",nullptr,&len)==ESP_ERR_NVS_NOT_FOUND;
}
// Replay only the exact sealed successor, never an older slot.
bool finish(Space& s,const DeviceConfig& next,uint32_t floor) {
    ConfigStore store;
    DeviceConfig old{};
    auto status=store.inspect(old);
    if (!ConfigStore::validate(next) || !ConfigService::validateFields(next) ||
        !next.generation || !protectedAt(s,floor)) return false;
    if (status==ConfigStatus::Valid && !memcmp(&old,&next,sizeof(old))) {
        if (floor!=next.generation && floor!=next.generation-1) return false;
    } else {
        if (floor!=next.generation-1 ||
            (floor ? status!=ConfigStatus::Valid || old.generation!=floor
                   : status!=ConfigStatus::Empty) || !store.save(next)) return false;
    }
    DeviceConfig check{};
    return store.inspect(check)==ConfigStatus::Valid &&
        !memcmp(&check,&next,sizeof(next)) && s.put("floor",next.generation) &&
        erasePending(s);
}
}
bool matches(const DeviceConfig& c) {
    Space s("fcstate");
    size_t len=0;
    return c.generation && protectedAt(s,c.generation) &&
        nvs_get_blob(s.h,"pending",nullptr,&len)==ESP_ERR_NVS_NOT_FOUND;
}
bool write(DeviceConfig next) {
    Space s("fcstate");
    uint32_t floor=next.generation;
    size_t len=0;
    if (floor==UINT32_MAX || !protectedAt(s,floor) ||
        nvs_get_blob(s.h,"pending",nullptr,&len)!=ESP_ERR_NVS_NOT_FOUND ||
        !ConfigService::validateFields(next)) return false;
    next.generation++;
    ConfigStore::seal(next);
    DeviceConfig check{};
    len=sizeof(check);
    return nvs_set_blob(s.h,"pending",&next,len)==ESP_OK &&
        nvs_commit(s.h)==ESP_OK &&
        nvs_get_blob(s.h,"pending",&check,&len)==ESP_OK && len==sizeof(check) &&
        !memcmp(&check,&next,len) && finish(s,next,floor);
}
bool requestReset() {
    Space s("fcstate");
    return s.put("reset",1);
}
Boot recover(bool (*resetRadio)()) {
    Space s("fcstate"), identity("fcidentity");
    bool missing=false;
    uint32_t reset=0, floor=0, phase=0;
    if (!s.get("reset",reset,missing) || reset>1) return Boot::Locked;
    if (reset) {
        Space wifi("fcwifi"), slots("fcconfig");
        if (!sealLegacy(s) || (resetRadio && !resetRadio()) || !wifi.clear() || !slots.clear() ||
            !erasePending(s) || !s.put("floor",0) || !identity.put("guard38",1) ||
            !s.put("reset",0)) return Boot::Locked;
    }
    ConfigStore store;
    DeviceConfig c{}, pending{};
    auto status=store.inspect(c);
    bool virgin=false, noFloor=false;
    if (!identity.get("guard38",phase,missing) || (!missing && !phase) ||
        !marker(s,virgin) || !s.get("floor",floor,noFloor)) return Boot::Locked;
    size_t len=sizeof(pending);
    auto rc=nvs_get_blob(s.h,"pending",&pending,&len);
    if (rc!=ESP_OK && rc!=ESP_ERR_NVS_NOT_FOUND) return Boot::Locked;

    // Separate witness survives loss of fcstate. Only a first boot can enter
    // bootstrap. Its recorded purpose makes each step safe to repeat.
    enum : uint32_t { Active=1, Adopt=2, Blank=3, Import=4 };
    if (!phase) {
        if (!virgin || !noFloor || rc==ESP_OK) return Boot::Locked;
        if (status==ConfigStatus::Valid && c.generation && ConfigService::validateFields(c))
            phase=Adopt;
        else {
            bool blank=false;
            if (status!=ConfigStatus::Empty || !ConfigMigration::read(c,blank))
                return Boot::Locked;
            phase=blank ? Blank : Import;
        }
        if (!identity.put("guard38",phase)) return Boot::Locked;
    }
    if (phase!=Active) {
        if (phase>Import || (virgin && !noFloor)) return Boot::Locked;
        if (phase==Adopt && (status!=ConfigStatus::Valid || !c.generation ||
            !ConfigService::validateFields(c))) return Boot::Locked;
        if (virgin && !sealLegacy(s)) return Boot::Locked;
        if (noFloor) {
            floor=phase==Adopt ? c.generation : 0;
            if (!s.put("floor",floor)) return Boot::Locked;
        }
        if (phase==Import && rc!=ESP_OK && !floor) {
            bool blank=false;
            if (status!=ConfigStatus::Empty || !ConfigMigration::read(c,blank) ||
                blank || !write(c)) return Boot::Locked;
            floor=1;
            status=store.inspect(c);
        }
        if (phase==Blank && (floor || status!=ConfigStatus::Empty)) return Boot::Locked;
        if (phase==Import && floor>1) return Boot::Locked;
    } else if (virgin || noFloor) return Boot::Locked;

    if (rc==ESP_OK) {
        if (len!=sizeof(pending) || !finish(s,pending,floor)) return Boot::Locked;
        status=store.inspect(c);
        floor=pending.generation;
    }
    bool blank=status==ConfigStatus::Empty && !floor;
    if (!blank && (status!=ConfigStatus::Valid || !matches(c) ||
        !ConfigService::validateFields(c))) return Boot::Locked;
    if (phase!=Active && !identity.put("guard38",Active)) return Boot::Locked;
    return blank ? Boot::Blank : Boot::Ready;
}
}}
