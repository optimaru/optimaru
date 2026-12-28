#ifndef SLS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define SLS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>
#include <vector>

#include "sls/model/domain.hpp"

namespace sls {

// The raw total of every constraint, 0 or more. The default weights come in only with hardTotal()
// and softTotal().
struct Breakdown {
    std::int64_t teamConflictCost = 0;
    std::int64_t consecutiveHomeMatchesCost = 0;  // sum of run lengths >= 4
    std::int64_t consecutiveAwayMatchesCost = 0;  // sum of run lengths >= 4
    std::int64_t repeatMatchOnNextDayCost = 0;
    // In km, except the last.
    std::int64_t startToAwayHopCost = 0;
    std::int64_t homeToAwayHopCost = 0;
    std::int64_t awayToAwayHopCost = 0;
    std::int64_t awayToHomeHopCost = 0;
    std::int64_t awayToEndHopCost = 0;
    std::int64_t workdayClassicMatchesCost = 0;  // number of matches

    // Exact in int64: all default weights are integral.
    std::int64_t hardTotal() const;
    std::int64_t softTotal() const;
};

// The full recompute at the default weights: the final score of a default solve, and what the tests
// check the default assembly against. The formulas are in sls/score/constraint/*_cost.hpp.
// Unassigned matches cost nothing, which the construction needs.
class ScoreCalculator {
public:
    // Runs of this many rounds or more cost their length.
    static constexpr int MAX_CONSECUTIVE = 4;
    // The cost of one run of home (or away) rounds, in the form optimaru::RunRows takes. The start
    // does not matter.
    static std::int64_t runCost(int /*start*/, int length) {
        return length >= MAX_CONSECUTIVE ? length : 0;
    }

    static Score score(LeagueSchedule& schedule);
    static Breakdown computeBreakdown(LeagueSchedule& schedule);

    // Shared with the constraint components.

    // The cost of one team's home (or away) side: the lengths of all its runs of MAX_CONSECUTIVE or
    // more round indices. `cnt` has the matches per round index; several on one index count once.
    static std::int64_t runPenalty(const std::vector<int>& cnt);

    // Checks the ids, the distances, the round indices and the teams and round of every match
    // (std::invalid_argument) and fills the derived fields: pair ids, the dense round numbers and
    // an empty distance matrix. Does nothing on a prepared schedule. Must run before scoring.
    static void prepare(LeagueSchedule& schedule);

    // prepare() again, for a schedule whose teams, rounds, matches or distances may have changed.
    static void refresh(LeagueSchedule& schedule);

    // Throws std::invalid_argument for a Match::round that is neither -1 nor a position in
    // `rounds`.
    static void requireRoundsInRange(const LeagueSchedule& schedule);
};

}  // namespace sls

#endif  // SLS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
