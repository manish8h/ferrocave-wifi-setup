#include "Guard.h"
#include "ConfigService.h"
#include <cassert>
#include <iostream>
using namespace FerroCave;
DeviceConfig make() {
    DeviceConfig c{};
    ConfigStore::initialize(c);
    strcpy(c.ssid,"old-net"); strcpy(c.hostname,"ferrocave");
    strcpy(c.wifiPassword,"wifi-old"); strcpy(c.adminPassword,"original-admin");
    return c;
}
void legacy() {
    auto c=make();
    auto put=[](String k,const char* v){nvs_set_blob("fcwifi",k,v,strlen(v)+1);};
    put("ssid",c.ssid); put("device",c.hostname);
    put("password",c.wifiPassword); put("adminPass",c.adminPassword);
}
void update() {
    ConfigService s; DeviceConfig c{};
    assert(s.begin() && s.snapshot(c));
    strcpy(c.adminPassword,"replacement-admin");
    strcpy(c.ssid,"new-net"); strcpy(c.wifiPassword,"wifi-new");
    auto r=s.commit(c);
    if (!fail) assert(r==CommitResult::Success);
    else if (r!=CommitResult::Success) assert(!s.ready());
}
void verify(bool changed) {
    ConfigService s;
    assert(Guard::recover()==Boot::Ready && s.begin());
    assert(s.adminPassword()==(changed?"replacement-admin":"original-admin"));
    assert(s.ssid()==(changed?"new-net":"old-net"));
    assert(s.wifiPassword()==(changed?"wifi-new":"wifi-old"));
}
template<class F,class Check> void sweep(const char* label,F action,Check check) {
    auto before=db; step=0; action(); int total=step;
    assert(total>0);
    for(int i=1;i<=total;i++) {
        db=before; step=0; cut=i;
        try {action(); assert(false);} catch (Loss&) {}
        cut=0; check(); check();
    }
    std::cout<<label<<" passed "<<total<<" cut points\n";
}
int main() {
    sweep("blank bootstrap",[]{assert(Guard::recover()==Boot::Blank);},
        []{assert(Guard::recover()==Boot::Blank);});
    db.clear(); legacy();
    sweep("legacy migration",[]{verify(false);},[]{verify(false);});
    db.clear(); assert(ConfigStore().save(make()));
    sweep("V3.7 adoption",[]{verify(false);},[]{verify(false);});
    db.clear();
    assert(Guard::recover()==Boot::Blank);
    sweep("provision",[]{assert(Guard::write(make()));},[]{verify(false);});
    auto baseline=db;
    sweep("credentials",update,[]{verify(true);});
    auto latest=db;
    for(int i=1;i<=8;i++) {
        db=baseline; step=0; fail=i; update(); fail=0;
        verify(i!=1);
    }
    db=latest; legacy();
    db["fcconfig"].erase("slotB");
    assert(Guard::recover()==Boot::Locked);
    ConfigService stale; assert(!stale.begin());
    db["fcconfig"].clear(); assert(Guard::recover()==Boot::Locked);
    db=latest; db["fcconfig"]["slotB"][20]^=1;
    assert(Guard::recover()==Boot::Locked);
    db=latest; db.erase("fcstate"); assert(Guard::recover()==Boot::Locked);
    db=latest; db["fcstate"].erase("floor"); assert(Guard::recover()==Boot::Locked);
    db=latest; db["fcstate"].erase("noLegacy");
    assert(Guard::recover()==Boot::Locked);
    db=baseline; cut=1; step=0;
    try { update(); } catch (Loss&) {}
    cut=0;
    auto interrupted=db;
    db["fcstate"]["pending"][23]^=1;
    assert(Guard::recover()==Boot::Locked);
    db=interrupted;
    sweep("interrupted update replay",[]{verify(true);},[]{verify(true);});
    db=interrupted;
    assert(Guard::requestReset());
    assert(Guard::recover([]{return false;})==Boot::Locked);
    assert(Guard::recover([]{return true;})==Boot::Blank);
    db=latest; legacy(); auto identity=db["fcidentity"];
    sweep("reset",[]{assert(Guard::requestReset()); assert(Guard::recover()==Boot::Blank);},
        [&]{assert(Guard::recover()==Boot::Blank && db["fcidentity"]==identity &&
                  db["fcwifi"].empty() && db["fcconfig"].empty());});
    legacy(); assert(Guard::recover()==Boot::Blank);
    db.clear(); legacy(); verify(false); verify(false);
    db.clear(); legacy(); db["fcwifi"].erase("adminPass");
    assert(Guard::recover()==Boot::Locked);
    db.clear(); ConfigStore store; assert(store.save(make())); verify(false);
    auto c=make(); c.generation=UINT32_MAX; ConfigStore::seal(c);
    assert(store.writeRecord("slotA",c));
    nvs_set_u32("fcstate","floor",UINT32_MAX);
    assert(!Guard::write(c));
    std::cout<<"write failures, rollback, legacy, adoption and overflow passed\n";
}
