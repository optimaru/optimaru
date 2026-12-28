// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_COST_SHAPING_HPP
#define OPTIMARU_SCORE_CONSTRAINT_COST_SHAPING_HPP

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/levels.hpp"

namespace optimaru {

// Raises a cost's magnitude to `exponent` and keeps its sign. 1 is the identity; 2 or 3 make
// concentrated violations disproportionately expensive.
inline double shape_cost(double cost, double exponent) {
    if (exponent == 1.0 || cost == 0.0) return cost;
    return cost < 0.0 ? -std::pow(-cost, exponent) : std::pow(cost, exponent);
}

// The full shaping of one raw cost x, applied per evaluated unit (or to a global's single total).
// The other comments refer here.
//
//   clip = true  (threshold, the default):
//       sign(x) * max(0, |x| - offset) ^ exponent
//       Only the part of |x| beyond the offset counts; x = 0 stays 0. A negative offset adds
//       |offset| to every non-zero x, a fixed charge, so the shaping jumps at x = 0.
//   clip = false (the literal formula):
//       shape_cost(x - offset, exponent)
//       Every evaluated unit counts, a raw 0 included: below the offset the value is a reward.
//
// offset = 0 is shape_cost(x, exponent) in both modes, bit for bit. The Python mirror
// (_constraint.py shape) follows it step for step, so that both give the same double.
inline double shape_cost(double cost, double exponent, double offset, bool clip) {
    if (offset == 0.0) return shape_cost(cost, exponent);
    if (!clip) return shape_cost(cost - offset, exponent);
    if (cost == 0.0) return 0.0;
    const double excess = std::fabs(cost) - offset;
    if (!(excess > 0.0)) return 0.0;
    const double shaped = shape_cost(excess, exponent);
    return cost < 0.0 ? -shaped : shaped;
}

// Whether the shaping is discontinuous at x = 0: 0 there, |offset|^exponent just beside it. A
// rounding residue on a raw cost that should be 0 would then be charged in full, so the objective
// takes such raw costs from cost() instead of adding up deltas.
inline bool shaping_jumps_at_zero(double offset, bool clip) { return clip && offset < 0.0; }

// One contribution: weight * shape_cost(...), and exactly 0 at weight 0, where shaping first could
// give 0 * inf = NaN. Every contribution goes through here; the Python mirror (_constraint.py
// _contribution) follows the same rule.
inline double weighted_cost(double weight, double cost, double exponent) {
    if (weight == 0.0) return 0.0;
    return weight * shape_cost(cost, exponent);
}
inline double weighted_cost(double weight, double cost, double exponent, double offset, bool clip) {
    if (weight == 0.0) return 0.0;
    return weight * shape_cost(cost, exponent, offset, clip);
}

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_COST_SHAPING_HPP
