#pragma once
#include <cstdint>
#include <cstring>
#include <string>
using String=std::string;
struct Log {
    void println(const char*) {}
    template<class... T> void printf(const char*,T...) {}
};
inline Log Serial;
