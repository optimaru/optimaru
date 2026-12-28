#ifndef TA_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define TA_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "ta/model/domain.hpp"
#include "optimaru/score/score.hpp"

namespace ta {

// The full recompute: calculate_score, the final score of a default solve, and what the tests check
// the default assembly against. The search never calls it.
class ScoreCalculator {
public:
    // Sets every task's employee and startTime from the task lists. Call it after the lists change,
    // before reading these fields.
    static void updateShadowVariables(TaskAssigningSolution& solution);

    // Sets the derived fields and solution.score, at the default weights:
    //
    //   hard   missing skills per task
    //   soft0  1 per unassigned task
    //   soft1  squared end time per employee
    //   soft2  end time x 4 (critical) / x 2 (major) / x 1 (minor)
    static Score score(TaskAssigningSolution& solution);

    // The same as the engine's score type (ta/model/domain.hpp).
    static optimaru::Score calculateEngineScore(TaskAssigningSolution& solution);
};

}  // namespace ta

#endif  // TA_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
