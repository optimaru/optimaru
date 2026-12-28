#ifndef FP_SCORE_CONSTRAINT_MAX_END_TIME_COST_HPP
#define FP_SCORE_CONSTRAINT_MAX_END_TIME_COST_HPP

#include "fp/score/constraint/common.hpp"

namespace fp {

// Minutes past the end time a job must not miss. Per line: the sum over its jobs of max(0, end -
// maxEndTime). Unassigned jobs cost nothing here (unassignedJobsCost).
struct MaxEndTimeCost final : detail::LineTimesConstraint<MaxEndTimeCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxEndTimeCost(double weight = kDefaultWeight)
        : detail::LineTimesConstraint<MaxEndTimeCost>("maxEndTimeCost", weight, kDefaultLevel) {}
    static std::int64_t of(const Line& /*line*/, const detail::LineTimes::State& times) {
        return times.pastMaxEnd;
    }
};

}  // namespace fp

#endif  // FP_SCORE_CONSTRAINT_MAX_END_TIME_COST_HPP
