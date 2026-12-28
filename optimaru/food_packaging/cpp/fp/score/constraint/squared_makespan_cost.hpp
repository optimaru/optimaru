#ifndef FP_SCORE_CONSTRAINT_SQUARED_MAKESPAN_COST_HPP
#define FP_SCORE_CONSTRAINT_SQUARED_MAKESPAN_COST_HPP

#include "fp/score/constraint/common.hpp"

namespace fp {

// The square of the time each line is busy, which spreads the jobs over the lines. Per line: (end
// of its last job - line start)^2 in minutes^2, 0 for an empty line. The raw cost is already
// squared: the exponent shapes it further.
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
