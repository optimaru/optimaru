#ifndef SLS_SCORE_CONSTRAINT_CONSECUTIVE_HOME_MATCHES_COST_HPP
#define SLS_SCORE_CONSTRAINT_CONSECUTIVE_HOME_MATCHES_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Teams at home on four or more consecutive round indices:
//
//   cost = sum over teams of the length of every home run of 4 or more
//
// The whole length counts (a run of 4 costs 4), and several home matches on one index count once.
struct ConsecutiveHomeMatchesCost final : TeamSideRunConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ConsecutiveHomeMatchesCost(double weight = kDefaultWeight)
        : TeamSideRunConstraint("consecutiveHomeMatchesCost", weight, kDefaultLevel) {}
    int teamOf(const Match& match) const override { return match.homeTeam; }
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_CONSECUTIVE_HOME_MATCHES_COST_HPP
