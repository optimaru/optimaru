// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_COUNT_HPP
#define OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_COUNT_HPP

#include <algorithm>

namespace optimaru {

// How many of its `n` candidates (n >= 1) a ruin removes: `drawn`, at most n - 1 and
// max_ruin_count, and always at least one.
inline int kick_ruin_count(int drawn, int n, int max_ruin_count) {
    return std::clamp(drawn, 1, std::max(1, std::min(n - 1, max_ruin_count)));
}

// The same without a maximum: at least one, at most n - 1.
inline int clamp_ruin_count(int drawn, int n) { return kick_ruin_count(drawn, n, n - 1); }

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_COUNT_HPP
