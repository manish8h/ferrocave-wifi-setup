#pragma once
#include "nvs.h"
struct Preferences {
    String h;
    bool begin(const char* ns,bool) { h=ns; return true; }
    size_t putBytes(const char* k,const void* p,size_t n) {
        return nvs_set_blob(h,k,p,n) || nvs_commit(h) ? 0 : n;
    }
    void end() {}
};
