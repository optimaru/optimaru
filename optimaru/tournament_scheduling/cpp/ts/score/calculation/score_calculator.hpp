#ifndef TS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define TS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>
#include <vector>

#include "ts/model/domain.hpp"

namespace ts {

// What the constraints need: the checks. And the default score, for calculate_score, for the final
// score of a default solve and for the tests. An unassigned assignment (team == -1) contributes
// nothing.
class ScoreCalculator {
public:
    // The score of the default constraints, built from nothing. Calls validate() first, as
    // Solver::solve() does. Also stores schedule.score.
    static Score score(TournamentSchedule& schedule);

    // Throws std::invalid_argument for a team or day index out of range (-1 is allowed for an
    // assignment's team), a repeated assignment id and a repeated team name.
    static void validate(const TournamentSchedule& schedule);

    static std::int64_t pairs(std::int64_t n) { return n * (n - 1) / 2; }

    // See optimaru::unfairness (score/constraint/fairness.hpp).
    static double unfairness(const std::vector<std::int64_t>& loads);
};

}  // namespace ts

#endif  // TS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
