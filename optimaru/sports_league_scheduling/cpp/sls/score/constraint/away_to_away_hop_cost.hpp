#ifndef SLS_SCORE_CONSTRAINT_AWAY_TO_AWAY_HOP_COST_HPP
#define SLS_SCORE_CONSTRAINT_AWAY_TO_AWAY_HOP_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Soft, weight 1: awayToAwayHopCost — a team visiting on two consecutive round
// indices travels straight from one host to the next. The pair is (m1 on
// index i, m2 on index i + 1) with m2.away == m1.away. Raw cost (one global
// total) = the summed dist(m1.home, m2.home) in km; 0 = no such hop.
struct AwayToAwayHopCost final : RoundIndexPairConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit AwayToAwayHopCost(double weight = kDefaultWeight)
        : RoundIndexPairConstraint("awayToAwayHopCost", weight, kDefaultLevel) {}

protected:
    void forEachPair(const LeagueSchedule& schedule, int matchIndex, int index,
                     PairSink& sink) const override {
        const Match& match = schedule.matches[matchIndex];
        for (int later : visiting(match.awayTeam, index + 1)) {
            if (later == matchIndex) continue;  // the leave half of a move to index + 1
            sink.pair(later, schedule.distance(match.homeTeam, schedule.matches[later].homeTeam));
        }
        for (int earlier : visiting(match.awayTeam, index - 1)) {
            if (earlier == matchIndex) continue;  // the leave half of a move to index - 1
            sink.pair(earlier,
                      schedule.distance(schedule.matches[earlier].homeTeam, match.homeTeam));
        }
    }
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_AWAY_TO_AWAY_HOP_COST_HPP
