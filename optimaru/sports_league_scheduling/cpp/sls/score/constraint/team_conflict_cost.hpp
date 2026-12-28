#ifndef SLS_SCORE_CONSTRAINT_TEAM_CONFLICT_COST_HPP
#define SLS_SCORE_CONSTRAINT_TEAM_CONFLICT_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Pairs of matches on one round index that share a team:
//
//   cost = number of such pairs
//
// A pair that shares both teams (a match and its reverse) counts once.
struct TeamConflictCost final : RoundIndexPairConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TeamConflictCost(double weight = kDefaultWeight)
        : RoundIndexPairConstraint("teamConflictCost", weight, kDefaultLevel) {}

protected:
    void forEachPair(const LeagueSchedule& schedule, int matchIndex, int index,
                     PairSink& sink) const override {
        const Match& match = schedule.matches[matchIndex];
        // Every other match on the index with either team, once: those of the home team, then those
        // of the away team without the home team.
        const auto pairs = [&](MatchSpan matches, bool skipHomeTeam) {
            for (int other : matches) {
                if (other == matchIndex) continue;
                const Match& opponent = schedule.matches[other];
                if (skipHomeTeam &&
                    (opponent.homeTeam == match.homeTeam || opponent.awayTeam == match.homeTeam)) {
                    continue;
                }
                sink.pair(other, 1);
            }
        };
        pairs(hosting(match.homeTeam, index), false);
        pairs(visiting(match.homeTeam, index), false);
        pairs(hosting(match.awayTeam, index), true);
        pairs(visiting(match.awayTeam, index), true);
    }

    // The same count without a walk in most cases: the other matches of each team, less those that
    // have both teams. These are looked for only when both teams have another match there.
    std::int64_t marginal(const LeagueSchedule& schedule, int matchIndex,
                          int index) const override {
        const Match& match = schedule.matches[matchIndex];
        const MatchSpan homeHosts = hosting(match.homeTeam, index);
        const MatchSpan homeVisits = visiting(match.homeTeam, index);
        const MatchSpan awayHosts = hosting(match.awayTeam, index);
        const MatchSpan awayVisits = visiting(match.awayTeam, index);
        // The match is in these lists when it is placed on this index (a join). It is not on a
        // leave, nor in the leave half of a move, which is priced once the match is on its new
        // index.
        const std::int64_t self =
                placed(matchIndex) && schedule.roundIndexOf(match.round) == index ? 1 : 0;
        const std::int64_t withHome =
                static_cast<std::int64_t>(homeHosts.size() + homeVisits.size()) - self;
        const std::int64_t withAway =
                static_cast<std::int64_t>(awayHosts.size() + awayVisits.size()) - self;
        if (withHome == 0 || withAway == 0) return withHome + withAway;
        std::int64_t both = 0;
        for (int other : homeHosts) {
            if (other != matchIndex && schedule.matches[other].awayTeam == match.awayTeam) ++both;
        }
        for (int other : homeVisits) {  // the match itself is never one of them
            if (schedule.matches[other].homeTeam == match.awayTeam) ++both;
        }
        return withHome + withAway - both;
    }
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_TEAM_CONFLICT_COST_HPP
