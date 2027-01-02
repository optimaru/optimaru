#ifndef TA_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define TA_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "ta/model/domain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace ta {

// The four levels as the calculator keeps them. Decoding the folded engine score would turn a
// medium total of 10^9 or more into hard units. soft1 is the whole kMakespanUnit units of the
// squaredMakespanCost picks on soft, soft2 the rest of the level. A division of the total by 10^7
// would move one unit into soft1 when the end times reach 10^7. soft1 * 10^7 + soft2 is always the
// soft level.
Score levelScoreOf(const optimaru::DecomposedObjective<TaskAssigningSolution>& calculator);

class ScoreCalculator {
public:
    // Sets every task's employee and startTime from the task lists. Call it after the lists change,
    // before reading these fields.
    static void updateShadowVariables(TaskAssigningSolution& solution);

    // Sets the derived fields and solution.score: the default constraints, scored from nothing.
    static Score score(TaskAssigningSolution& solution);
};

}  // namespace ta

#endif  // TA_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
