#ifndef CS_SCORE_CONSTRAINT_CONTENT_AUDIENCE_LEVEL_FLOW_VIOLATION_COST_HPP
#define CS_SCORE_CONSTRAINT_CONTENT_AUDIENCE_LEVEL_FLOW_VIOLATION_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// A lower-level talk that ends after a higher-level talk of the same content starts. Raw cost =
// shared content tags x both durations per pair.
struct ContentAudienceLevelFlowViolationCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit ContentAudienceLevelFlowViolationCost(double weight = kDefaultWeight)
        : BreakdownConstraint("contentAudienceLevelFlowViolationCost", weight, kDefaultLevel,
                              &Breakdown::contentAudienceLevelFlowViolationCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_CONTENT_AUDIENCE_LEVEL_FLOW_VIOLATION_COST_HPP
