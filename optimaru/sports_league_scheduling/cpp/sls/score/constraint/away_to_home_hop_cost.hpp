#ifndef SLS_SCORE_CONSTRAINT_AWAY_TO_HOME_HOP_COST_HPP
#define SLS_SCORE_CONSTRAINT_AWAY_TO_HOME_HOP_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Soft, weight 1: awayToHomeHopCost — a team visiting on one round index and
// hosting on the next travels back home. The pair is (m1 on index i, m2 on
// index i + 1) with m2.home == m1.away, and the distance is the earlier
// match's own dist(m1.home, m1.away) — it depends only on m1, so as the LATER
// match a candidate contributes the earlier one's distance instead of its
// own. Raw cost (one global total) = the summed km; 0 = no such hop.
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
