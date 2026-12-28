#ifndef SLS_SCORE_CONSTRAINT_CONSECUTIVE_AWAY_MATCHES_COST_HPP
#define SLS_SCORE_CONSTRAINT_CONSECUTIVE_AWAY_MATCHES_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Teams away on four or more consecutive round indices:
//
//   cost = sum over teams of the length of every away run of 4 or more
struct ConsecutiveAwayMatchesCost final : TeamSideRunConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ConsecutiveAwayMatchesCost(double weight = kDefaultWeight)
        : TeamSideRunConstraint("consecutiveAwayMatchesCost", weight, kDefaultLevel) {}
    int teamOf(const Match& match) const override { return match.awayTeam; }
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_CONSECUTIVE_AWAY_MATCHES_COST_HPP
