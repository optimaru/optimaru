#ifndef SLS_SCORE_CONSTRAINT_HOME_TO_AWAY_HOP_COST_HPP
#define SLS_SCORE_CONSTRAINT_HOME_TO_AWAY_HOP_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Soft, weight 1: homeToAwayHopCost — a team hosting on one round index and
// visiting on the next travels from its own home to the next host's home. The
// pair is (m1 on index i, m2 on index i + 1) with m2.away == m1.home. Raw cost
// (one global total) = the summed dist(m1.home, m2.home) in km; 0 = no such
// hop.
struct HomeToAwayHopCost final : RoundIndexPairConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit HomeToAwayHopCost(double weight = kDefaultWeight)
        : RoundIndexPairConstraint("homeToAwayHopCost", weight, kDefaultLevel) {}

protected:
    void forEachPair(const LeagueSchedule& schedule, int matchIndex, int index,
                     PairSink& sink) const override {
        const Match& match = schedule.matches[matchIndex];
        // As the earlier match of the pair: its host visits on the next index.
        for (int later : visiting(match.homeTeam, index + 1)) {
            sink.pair(later, schedule.distance(match.homeTeam, schedule.matches[later].homeTeam));
        }
        // As the later match of the pair: its visitor hosted on the index before.
        for (int earlier : hosting(match.awayTeam, index - 1)) {
            sink.pair(earlier,
                      schedule.distance(schedule.matches[earlier].homeTeam, match.homeTeam));
        }
    }
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_HOME_TO_AWAY_HOP_COST_HPP
