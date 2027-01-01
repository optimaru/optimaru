// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_UTILS_RANDOM_HPP
#define OPTIMARU_UTILS_RANDOM_HPP

#include <cmath>
#include <cstdint>
#include <random>
#include <utility>

namespace optimaru {

// Use these on a std::mt19937_64 instead of a std:: distribution, std::shuffle or std::sample.
// Those differ between libstdc++ and libc++, so a seeded solve would end differently on Linux and
// macOS; tests/test_layout.py keeps them out of core/ and the use cases' C++. Never put two draws
// in the arguments of one call: compilers evaluate them in different orders. tests/engine pins the
// first outputs.
//
// Only the draws are guaranteed. Floating-point results can still differ between platforms in the
// last bit (std::exp, std::log, fused multiply-add).

// Uniform in [0, n); 0 when n <= 0. One draw and a modulo (bias about n / 2^64): a rejection loop
// would change every seeded result.
inline int random_index(std::mt19937_64& rng, int n) {
    if (n <= 0) return 0;
    return static_cast<int>(rng() % static_cast<std::uint64_t>(n));
}

// Uniform in [lo, hi], for lo <= hi and hi - lo < INT_MAX.
inline int random_int(std::mt19937_64& rng, int lo, int hi) {
    return lo + random_index(rng, hi - lo + 1);
}

// Uniform in [0, 1): the top 53 bits of one draw.
inline double random_unit(std::mt19937_64& rng) {
    return static_cast<double>(rng() >> 11) * 0x1.0p-53;
}

// Uniform in [lo, hi).
inline double random_real(std::mt19937_64& rng, double lo, double hi) {
    return lo + (hi - lo) * random_unit(rng);
}

// True with probability p.
inline bool random_bool(std::mt19937_64& rng, double p) { return random_unit(rng) < p; }

// Standard normal, by Box-Muller from two draws. The second variate is dropped, so no state is
// kept.
inline double random_normal(std::mt19937_64& rng) {
    const double u1 = 1.0 - random_unit(rng);  // (0, 1]: log(0) never happens
    const double u2 = random_unit(rng);
    return std::sqrt(-2.0 * std::log(u1)) * std::cos(6.283185307179586 * u2);
}

// Fisher-Yates shuffle of [first, last), random-access iterators.
template <typename RandomIt>
void random_shuffle(RandomIt first, RandomIt last, std::mt19937_64& rng) {
    const auto n = last - first;
    for (auto i = n - 1; i > 0; --i) {
        const auto j = static_cast<decltype(i)>(rng() % static_cast<std::uint64_t>(i + 1));
        using std::swap;
        swap(first[i], first[j]);
    }
}

// Seeded draws for generators that must build the same instance on every platform, such as the use
// cases' demo data.
class PortableRandom {
public:
    explicit PortableRandom(std::uint64_t seed) : engine_(seed) {}

    // Uniform in [0, bound); 0 when bound <= 0.
    int next_int(int bound) { return random_index(engine_, bound); }

    // Uniform in [0, bound); 0 when bound <= 0.
    std::int64_t next_long(std::int64_t bound) {
        if (bound <= 0) return 0;
        return static_cast<std::int64_t>(engine_() % static_cast<std::uint64_t>(bound));
    }

    // Uniform in [0, 1).
    double next_double() { return random_unit(engine_); }

private:
    std::mt19937_64 engine_;
};

}  // namespace optimaru

#endif  // OPTIMARU_UTILS_RANDOM_HPP
