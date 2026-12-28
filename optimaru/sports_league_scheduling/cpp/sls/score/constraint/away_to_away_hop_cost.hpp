#ifndef SLS_SCORE_CONSTRAINT_AWAY_TO_AWAY_HOP_COST_HPP
#define SLS_SCORE_CONSTRAINT_AWAY_TO_AWAY_HOP_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Km from one host to the next for a team that is away on two consecutive round indices:
//
//   cost = sum of dist(m1.home, m2.home) over m1 on i, m2 on i + 1 with m2.away == m1.away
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
