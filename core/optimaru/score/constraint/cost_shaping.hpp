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

// Sign-preserving power shaping: raise a cost's magnitude to `exponent`
// without flipping rewards (negative costs) into penalties. exponent == 1 is
// the identity; 2/3 make concentrated per-unit violations disproportionately
// expensive (a superlinear penalty curve).
inline double shape_cost(double cost, double exponent) {
    if (exponent == 1.0 || cost == 0.0) return cost;
    return cost < 0.0 ? -std::pow(-cost, exponent) : std::pow(cost, exponent);
}

// The full shaping of one raw cost x (one unit of a unit constraint, or a
// global constraint's single total) with the exponent, offset and clip knobs.
// This is the canonical statement of the formula; the other comments refer
// here.
//
//   clip = true  (threshold, the default):
//       sign(x) * max(0, |x| - offset) ^ exponent
//       Only the part of |x| beyond the offset counts; x = 0 stays 0 at any
//       offset (sign(0) = 0). A negative offset adds |offset| to every
//       non-zero x: a fixed charge per non-zero unit, so the shaping jumps
//       at x = 0 (see shaping_jumps_at_zero).
//   clip = false (the literal formula):
//       shape_cost(x - offset, exponent)
//       Every evaluated unit counts, a raw 0 included: below the offset the
//       shaped value is negative, i.e. a reward ((x - 10)^3 at offset 10).
//
// The formula applies per evaluated unit (per vehicle, per slot, ...), not
// once over the total violation. offset = 0 is shape_cost(x, exponent) in both
// modes, bit for bit (the plain shaping). The Python mirror (_constraint.py
// shape) is the same formula, step for step, so both give the same double.
inline double shape_cost(double cost, double exponent, double offset, bool clip) {
    if (offset == 0.0) return shape_cost(cost, exponent);
    if (!clip) return shape_cost(cost - offset, exponent);
    if (cost == 0.0) return 0.0;
    const double excess = std::fabs(cost) - offset;
    if (!(excess > 0.0)) return 0.0;
    const double shaped = shape_cost(excess, exponent);
    return cost < 0.0 ? -shaped : shaped;
}

// Is the shaping discontinuous at x = 0? Only the threshold with a negative
// offset is: 0 at x == 0 exactly, |offset|^exponent just beside it. Every
// other combination is continuous there, so a rounding residue on a raw cost
// that should be 0 (raw + d - d with real-valued deltas) shifts its
// contribution by a rounding residue too. Here it would be charged the whole
// fixed charge, so the objective gives such a constraint its raw costs
// exactly, as cost() computes them, instead of accumulating deltas
// (compile_unit_dispatch, and the previews: rebuild).
inline bool shaping_jumps_at_zero(double offset, bool clip) { return clip && offset < 0.0; }

// One contribution: weight * shape_cost(cost, exponent[, offset, clip]), and
// exactly 0 at weight 0 without shaping the cost at all. An opt-in
// constraint left at weight 0 contributes nothing whatever its exponent or
// offset: shaping first would give 0 * inf = NaN once cost^exponent leaves
// the double range, and that NaN would be refused as a non-finite
// contribution (levels.hpp, rule 1). Every contribution the objective
// computes goes through here; the Python score() mirror (_constraint.py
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
