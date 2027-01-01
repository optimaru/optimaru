// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_TESTING_CHECK_HPP
#define OPTIMARU_TESTING_CHECK_HPP

#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace optimaru::testing {

// check() for the C++ test binaries: one PASS / FAIL line per expectation, and a count of failures
// that main() turns into the exit code. For this repository's tests only, not part of the engine's
// API.
inline int failures = 0;

inline void check(bool ok, const std::string& label) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", label.c_str());
    if (!ok) ++failures;
}

// Whether call() throws std::invalid_argument.
template <class Call>
bool throwsInvalid(Call&& call) {
    try {
        call();
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

// Equal hard levels, and soft levels equal up to rounding.
template <class Score>
bool sameScore(const Score& a, const Score& b) {
    return a.hard == b.hard && std::fabs(a.soft - b.soft) < 1e-9;
}

}  // namespace optimaru::testing

#endif  // OPTIMARU_TESTING_CHECK_HPP
