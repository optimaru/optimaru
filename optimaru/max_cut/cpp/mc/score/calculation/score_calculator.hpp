#ifndef MC_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define MC_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "mc/model/domain.hpp"

namespace mc {

// What the constraints need: the checks and the lookups. And the default score.
class ScoreCalculator {
public:
    // The score of the default constraints, from nothing. Stored in problem.score too; sets
    // problem.scored. For unassigned vertices (-1) see mc/model/domain.hpp.
    static Score score(MaxCutProblem& problem);

    // Checks the problem, sizes an empty `side` or `fixedSide` (all -1) and rebuilds the derived
    // lookups on every call, O(vertices + edges + pairs). Throws std::invalid_argument on a
    // repeated vertex id, an index out of range, a negative edge weight, a side outside -1..1, a
    // side vector of the wrong length, or size bounds outside 0 <= min <= max <= |V|.
    static void prepare(MaxCutProblem& problem);
};

}  // namespace mc

#endif  // MC_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
