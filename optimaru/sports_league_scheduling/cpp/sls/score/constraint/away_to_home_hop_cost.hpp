#ifndef SLS_SCORE_CONSTRAINT_AWAY_TO_HOME_HOP_COST_HPP
#define SLS_SCORE_CONSTRAINT_AWAY_TO_HOME_HOP_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Km back home for a team that is away on one round index and at home on the next:
//
//   cost = sum of dist(m1.home, m1.away) over m1 on i, m2 on i + 1 with m2.home == m1.away
//
// The distance is the earlier match's own, so as the later match of a pair a match adds the
// distance of the earlier one.
struct AwayToHomeHopCost final : RoundIndexPairConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit AwayToHomeHopCost(double weight = kDefaultWeight)
        : RoundIndexPairConstraint("awayToHomeHopCost", weight, kDefaultLevel) {}

protected:
    void forEachPair(const LeagueSchedule& schedule, int matchIndex, int index,
                     PairSink& sink) const override {
        const Match& match = schedule.matches[matchIndex];
        for (int later : hosting(match.awayTeam, index + 1)) {
            sink.pair(later, schedule.distance(match.homeTeam, match.awayTeam));
        }
        for (int earlier : visiting(match.homeTeam, index - 1)) {
            const Match& previous = schedule.matches[earlier];
            sink.pair(earlier, schedule.distance(previous.homeTeam, previous.awayTeam));
        }
    }
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_AWAY_TO_HOME_HOP_COST_HPP
