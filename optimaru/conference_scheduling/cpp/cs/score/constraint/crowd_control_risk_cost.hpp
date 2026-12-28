#ifndef CS_SCORE_CONSTRAINT_CROWD_CONTROL_RISK_COST_HPP
#define CS_SCORE_CONSTRAINT_CROWD_CONTROL_RISK_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Risky talks (crowd_control_risk > 0) in a timeslot that holds three or more of them. Raw cost =
// slot duration per such talk.
struct CrowdControlRiskCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit CrowdControlRiskCost(double weight = kDefaultWeight)
        : BreakdownConstraint("crowdControlRiskCost", weight, kDefaultLevel,
                              &Breakdown::crowdControlRiskCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_CROWD_CONTROL_RISK_COST_HPP
