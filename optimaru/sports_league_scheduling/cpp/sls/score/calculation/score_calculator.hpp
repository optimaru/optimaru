#ifndef SLS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define SLS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "sls/model/domain.hpp"

namespace sls {

// What the constraints need: the checks and the lookups. And the default score.
class ScoreCalculator {
public:
    // Runs of this many rounds or more cost their length.
    static constexpr int MAX_CONSECUTIVE = 4;
    // The cost of one run of home (or away) rounds, in the form optimaru::RunRows takes. The start
    // does not matter.
    static std::int64_t runCost(int /*start*/, int length) {
        return length >= MAX_CONSECUTIVE ? length : 0;
    }

    // The score of the default constraints, from nothing. Stored in schedule.score too. Unassigned
    // matches cost nothing, which the construction needs.
    static Score score(LeagueSchedule& schedule);

    // Checks the ids, the distances, the round indices and the teams and round of every match
    // (std::invalid_argument) and fills the derived fields: pair ids, the dense round numbers and
    // an empty distance matrix. Does nothing on a prepared schedule. Must run before scoring.
    static void prepare(LeagueSchedule& schedule);

    // prepare() again, for a schedule whose teams, rounds, matches or distances may have changed.
    static void refresh(LeagueSchedule& schedule);

private:
    // Throws std::invalid_argument for a Match::round that is neither -1 nor a position in
    // `rounds`.
    static void requireRoundsInRange(const LeagueSchedule& schedule);
};

}  // namespace sls

#endif  // SLS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
