#ifndef BP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define BP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "bp/model/domain.hpp"

namespace bp {

// What the constraints need: the checks and the lookups. And the default score.
class ScoreCalculator {
public:
    // The score of the default constraints, from nothing. Stored in problem.score too. Unassigned
    // items (bin == -1) contribute nothing.
    static Score score(BinPackingProblem& problem);

    // Checks the problem and rebuilds the derived lookups (only while BinPackingProblem::prepared
    // is false; the capacity and the bins are checked on every call). Throws std::invalid_argument
    // on a binCapacity <= 0, a repeated item id, a weight <= 0, a conflict with an unknown item or
    // twice the same one, or a bin outside -1..itemCount() - 1. Every component needs it to have
    // run; the solves and score() call it.
    static void prepare(BinPackingProblem& problem);

private:
    // The check of the bins alone.
    static void requireBinsInRange(const BinPackingProblem& problem);
};

}  // namespace bp

#endif  // BP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
