#ifndef SLS_SCORE_CONSTRAINT_TEAM_CONFLICT_COST_HPP
#define SLS_SCORE_CONSTRAINT_TEAM_CONFLICT_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Hard, weight 1: teamConflictCost — a team double-booked on one round index
// (day). Raw cost (one global total) = the number of unordered pairs of
// matches on the same round index that share at least one team; a pair
// sharing BOTH teams (a fixture and its reverse) still counts once, which is
// why the marginal counts matches rather than team occurrences. 0 = no team
// plays twice on one round index.
struct TeamConflictCost final : RoundIndexPairConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TeamConflictCost(double weight = kDefaultWeight)
        : RoundIndexPairConstraint("teamConflictCost", weight, kDefaultLevel) {}

protected:
    void forEachPair(const LeagueSchedule& schedule, int matchIndex, int index,
                     PairSink& sink) const override {
        const Match& match = schedule.matches[matchIndex];
        // Every other match on the index with either team, once: those with the
        // home team, then those with the away team but not the home team.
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

    // The same count without a walk in a valid neighbourhood: the other matches
    // of each team on the index, less those that have both teams, which are
    // only looked for when both teams have another match there.
    std::int64_t marginal(const LeagueSchedule& schedule, int matchIndex,
                          int index) const override {
        const Match& match = schedule.matches[matchIndex];
        const MatchSpan homeHosts = hosting(match.homeTeam, index);
        const MatchSpan homeVisits = visiting(match.homeTeam, index);
        const MatchSpan awayHosts = hosting(match.awayTeam, index);
        const MatchSpan awayVisits = visiting(match.awayTeam, index);
        // The match itself is in these lists when it is placed on this index
        // (a join); not on a leave, nor on the leave half of a move, which is
        // priced once the match is on its new index.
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
