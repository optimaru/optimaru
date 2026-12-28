#ifndef SLS_SCORE_CONSTRAINT_HOME_TO_AWAY_HOP_COST_HPP
#define SLS_SCORE_CONSTRAINT_HOME_TO_AWAY_HOP_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Km to the next host for a team that is at home on one round index and away on the next:
//
//   cost = sum of dist(m1.home, m2.home) over m1 on i, m2 on i + 1 with m2.away == m1.home
struct HomeToAwayHopCost final : RoundIndexPairConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit HomeToAwayHopCost(double weight = kDefaultWeight)
        : RoundIndexPairConstraint("homeToAwayHopCost", weight, kDefaultLevel) {}

protected:
    void forEachPair(const LeagueSchedule& schedule, int matchIndex, int index,
                     PairSink& sink) const override {
        const Match& match = schedule.matches[matchIndex];
        // As the earlier match of the pair.
        for (int later : visiting(match.homeTeam, index + 1)) {
            sink.pair(later, schedule.distance(match.homeTeam, schedule.matches[later].homeTeam));
        }
        // As the later match of the pair.
        for (int earlier : hosting(match.awayTeam, index - 1)) {
            sink.pair(earlier,
                      schedule.distance(schedule.matches[earlier].homeTeam, match.homeTeam));
        }
    }
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_HOME_TO_AWAY_HOP_COST_HPP
