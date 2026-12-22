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
}  // namespace detail

// The index of the lowest set bit; `word` must not be 0. C++17 has no <bit>.
inline int lowest_bit(std::uint64_t word) {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_ctzll(word);
#else
    return detail::lowest_bit_by_halving(word);
#endif
}

}  // namespace optimaru

#endif  // OPTIMARU_UTILS_BITS_HPP
