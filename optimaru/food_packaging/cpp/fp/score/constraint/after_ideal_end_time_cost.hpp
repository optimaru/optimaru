#ifndef FP_SCORE_CONSTRAINT_AFTER_IDEAL_END_TIME_COST_HPP
#define FP_SCORE_CONSTRAINT_AFTER_IDEAL_END_TIME_COST_HPP

#include "fp/score/constraint/common.hpp"

namespace fp {

// Minutes past the ideal end time. Per line: the sum over its jobs of max(0, end - idealEndTime).
// The weight is in units of the level in effect: medium minutes by default, without the fold's
// 10^10.
struct AfterIdealEndTimeCost final : detail::LineTimesConstraint<AfterIdealEndTimeCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit AfterIdealEndTimeCost(double weight = kDefaultWeight)
        : detail::LineTimesConstraint<AfterIdealEndTimeCost>("afterIdealEndTimeCost", weight,
                                                             kDefaultLevel) {}
    static std::int64_t of(const Line& /*line*/, const detail::LineTimes::State& times) {
        return times.pastIdealEnd;
    }
};

}  // namespace fp

#endif  // FP_SCORE_CONSTRAINT_AFTER_IDEAL_END_TIME_COST_HPP
