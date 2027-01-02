#ifndef BA_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define BA_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "ba/model/domain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace ba {

// What the constraints need: the lookups. And the default score.
class ScoreCalculator {
public:
    // The score of the default constraints, from nothing. Stored in plan.score too. An unassigned
    // stay (bed == -1) contributes nothing.
    static Score score(BedPlan& plan);

    // The three levels as the calculator keeps them. Decoding the folded engine score would put a
    // soft total of 10^9 or more, or the fraction of a medium total, on the wrong level.
    static Score levelsOf(const optimaru::DecomposedObjective<BedPlan>& calculator);

    // The same as the engine's score type.
    static optimaru::Score calculateEngineScore(BedPlan& plan) {
        return toEngineScore(score(plan));
    }

    // Gives the equipment names ids, flattens the room equipment and looks up each stay's specialty
    // priority per department. A second call does nothing (BedPlan::prepared). score() and solve()
    // call it.
    static void prepare(BedPlan& plan);
};

}  // namespace ba

#endif  // BA_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
