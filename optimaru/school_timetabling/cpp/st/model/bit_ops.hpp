#pragma once

// Bit counting for the day and period masks. MSVC has no __builtin_* functions, and not every x64
// CPU has POPCNT (C++17 has no <bit>). ctz and clz are undefined for 0.

#include <cstdint>

#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#endif

namespace st::bits {

inline int popcount(std::uint32_t x) {
#if defined(_MSC_VER) && !defined(__clang__)
    x = x - ((x >> 1) & 0x55555555u);
    x = (x & 0x33333333u) + ((x >> 2) & 0x33333333u);
    x = (x + (x >> 4)) & 0x0F0F0F0Fu;
    return static_cast<int>((x * 0x01010101u) >> 24);
#else
    return __builtin_popcount(x);
#endif
}

/// Trailing zeros.
inline int ctz(std::uint32_t x) {
#if defined(_MSC_VER) && !defined(__clang__)
    unsigned long index;
    _BitScanForward(&index, x);
    return static_cast<int>(index);
#else
    return __builtin_ctz(x);
#endif
}

/// Leading zeros.
inline int clz(std::uint32_t x) {
#if defined(_MSC_VER) && !defined(__clang__)
    unsigned long index;
    _BitScanReverse(&index, x);
    return 31 - static_cast<int>(index);
#else
    return __builtin_clz(x);
#endif
}

}  // namespace st::bits
