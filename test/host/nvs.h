#pragma once
#include "Arduino.h"
#include <map>
#include <vector>
using nvs_handle_t=std::string;
using esp_err_t=int;
constexpr int ESP_OK=0, ESP_ERR_NVS_NOT_FOUND=1, NVS_READONLY=0, NVS_READWRITE=1;
using Bytes=std::vector<uint8_t>;
using Database=std::map<String,std::map<String,Bytes>>;
inline Database db;
inline int cut=0, step=0, fail=0;
struct Loss {};
inline void boundary() { if (++step==cut) throw Loss{}; }
inline int nvs_open(const char* name,int mode,String* h) {
    if (!mode && !db.count(name)) return 1;
    *h=name; db[name]; return 0;
}
inline void nvs_close(String) {}
inline int nvs_commit(String) { boundary(); return step==fail ? 2 : 0; }
inline int nvs_set_blob(String h,String key,const void* p,size_t n) {
    if (step+1==fail) return 2;
    auto b=(const uint8_t*)p;
    db[h][key]=Bytes(b,b+n); boundary(); return 0;
}
inline int nvs_get_blob(String h,String key,void* p,size_t* n) {
    if (!db[h].count(key)) return 1;
    auto& v=db[h][key];
    if (p && *n<v.size()) return 2;
    if (p) memcpy(p,v.data(),v.size());
    *n=v.size(); return 0;
}
inline int nvs_get_str(String h,String k,char* p,size_t* n) {
    return nvs_get_blob(h,k,p,n);
}
#define SCALAR(T,N) inline int nvs_set_##N(String h,String k,T v) {return nvs_set_blob(h,k,&v,sizeof(v));} \
inline int nvs_get_##N(String h,String k,T* v) {size_t n=sizeof(T); int rc=nvs_get_blob(h,k,v,&n); return rc ? rc : (n==sizeof(T)?0:2);}
SCALAR(uint8_t,u8)
SCALAR(uint32_t,u32)
inline int nvs_erase_key(String h,String key) {
    if (!db[h].erase(key)) return 1;
    boundary(); return 0;
}
inline int nvs_erase_all(String h) {db[h].clear(); boundary(); return 0;}
