#ifndef SLS_SCORE_CONSTRAINT_AWAY_TO_END_HOP_COST_HPP
#define SLS_SCORE_CONSTRAINT_AWAY_TO_END_HOP_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Km the away team travels home after a match on a round index with none right after it (the last
// round, or the last before a gap):
//
//   cost(round) = sum over its matches of dist(home, away) if index + 1 does not exist, else 0
struct AwayToEndHopCost final : PerMatchConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit AwayToEndHopCost(double weight = kDefaultWeight)
        : PerMatchConstraint("awayToEndHopCost", weight, kDefaultLevel) {}
    double matchCost(const LeagueSchedule& schedule, int unit, int matchIndex) const override {
        const int index = schedule.roundIndexOf(unit);
        if (index != schedule.maxRoundIndex && schedule.roundIndexExists[index + 1]) return 0.0;
        const Match& match = schedule.matches[matchIndex];
        return static_cast<double>(schedule.distance(match.homeTeam, match.awayTeam));
    }
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_AWAY_TO_END_HOP_COST_HPP
