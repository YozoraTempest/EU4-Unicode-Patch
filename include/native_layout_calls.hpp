#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace eu4unicode {
inline bool layout_substring_caller(std::uintptr_t caller) noexcept {
    constexpr std::array<std::uintptr_t,11> callers{
        0x159f148,0x159f230,0x159f373,0x159fa18,0x159faec,0x159fc46,
        0x159fd48,0x159fe60,0x159feba,0x159ff80,0x15a00a0};
    return std::find(callers.begin(),callers.end(),caller)!=callers.end();
}
}
