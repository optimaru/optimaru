#ifndef FL_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define FL_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "fl/model/domain.hpp"

namespace fl {

// What the constraints need: the checks and the distances. And the default score, for
// calculate_score, for the final score of a default solve and for the tests. Unassigned consumers
// (facility == -1) contribute nothing.
class ScoreCalculator {
public:
    // The score of the default constraints, built from nothing. Also stores problem.score.
    static Score score(FacilityLocationProblem& problem);

    // Checks the problem and builds the distance matrices (only while
    // FacilityLocationProblem::prepared is false; the assignment is checked on every call). Must
    // run before scoring; score() and solve() call it.
    static void prepare(FacilityLocationProblem& problem);
};

}  // namespace fl

#endif  // FL_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
