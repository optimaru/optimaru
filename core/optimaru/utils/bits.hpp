// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.
#ifndef OPTIMARU_UTILS_BITS_HPP
#define OPTIMARU_UTILS_BITS_HPP

#include <cstdint>

namespace optimaru {

namespace detail {
// lowest_bit() by halving, for a compiler without the builtin (the Windows
// wheels); a test compares the two.
inline int lowest_bit_by_halving(std::uint64_t word) {
    int index = 0;
    for (int half = 32; half > 0; half /= 2) {
        if ((word & ((std::uint64_t{1} << half) - 1)) == 0) {
            word >>= half;
            index += half;
        }
    }
    return index;
}
// bit_count() in halves, likewise.
inline int bit_count_by_halves(std::uint64_t word) {
    word -= (word >> 1) & 0x5555555555555555u;
    word = (word & 0x3333333333333333u) + ((word >> 2) & 0x3333333333333333u);
    word = (word + (word >> 4)) & 0x0f0f0f0f0f0f0f0fu;
    return static_cast<int>((word * 0x0101010101010101u) >> 56);
}
}  // namespace detail

// The index of the lowest set bit; `word` must not be 0. C++17 has no <bit>.
inline int lowest_bit(std::uint64_t word) {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_ctzll(word);
#else
    return detail::lowest_bit_by_halving(word);
#endif
}

// How many bits are set.
inline int bit_count(std::uint64_t word) {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_popcountll(word);
#else
    return detail::bit_count_by_halves(word);
#endif
}

}  // namespace optimaru

#endif  // OPTIMARU_UTILS_BITS_HPP
