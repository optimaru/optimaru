#ifndef FP_SCORE_CONSTRAINT_SQUARED_MAKESPAN_COST_HPP
#define FP_SCORE_CONSTRAINT_SQUARED_MAKESPAN_COST_HPP

#include "fp/score/constraint/common.hpp"

namespace fp {

// Soft, weight 1: squaredMakespanCost — the SQUARE of how long each line
// stays busy, which is what balances work across lines instead of merely
// shortening the total. Raw cost per line = (end of its last job - line
// start)^2 in minutes^2; an empty line (and the unassigned pool) costs 0.
//
// The squaring lives in the raw cost rather than in `exponent` on purpose: the
// exponent shapes the raw cost of a unit before the weight, and here the
// square is the constraint's own definition, so a caller can still shape it
// further.
struct SquaredMakespanCost final : detail::LineTimesConstraint<SquaredMakespanCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit SquaredMakespanCost(double weight = kDefaultWeight)
        : detail::LineTimesConstraint<SquaredMakespanCost>("squaredMakespanCost", weight,
                                                           kDefaultLevel) {}
    static std::int64_t of(const Line& line, const detail::LineTimes::State& times) {
        const Minutes busy = times.end - line.startDateTime;  // 0 for an empty line
        return busy * busy;
    }
};

}  // namespace fp

#endif  // FP_SCORE_CONSTRAINT_SQUARED_MAKESPAN_COST_HPP
