#ifndef SLS_SCORE_CONSTRAINT_START_TO_AWAY_HOP_COST_HPP
#define SLS_SCORE_CONSTRAINT_START_TO_AWAY_HOP_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Km the away team travels from home to a match on a round index with none right before it (the
// first round, or the first after a gap):
//
//   cost(round) = sum over its matches of dist(away, home) if index - 1 does not exist, else 0
struct StartToAwayHopCost final : PerMatchConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit StartToAwayHopCost(double weight = kDefaultWeight)
        : PerMatchConstraint("startToAwayHopCost", weight, kDefaultLevel) {}
    double matchCost(const LeagueSchedule& schedule, int unit, int matchIndex) const override {
        const int index = schedule.roundIndexOf(unit);
        if (index != 0 && schedule.roundIndexExists[index - 1]) return 0.0;
        const Match& match = schedule.matches[matchIndex];
        return static_cast<double>(schedule.distance(match.awayTeam, match.homeTeam));
    }
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_START_TO_AWAY_HOP_COST_HPP
