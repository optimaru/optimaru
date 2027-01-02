#ifndef KS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define KS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "ks/model/domain.hpp"

namespace ks {

// What the constraints need: the checks and the lookups. And the default score.
class ScoreCalculator {
public:
    // The score of the default constraints, from nothing. Stored in problem.score too. Undecided
    // items (selected == -1) count as not selected.
    static Score score(KnapsackProblem& problem);

    // Checks the problem and rebuilds the derived lookups on every call, O(items + references).
    // Throws std::invalid_argument on an index out of range, a weight <= 0, a negative value,
    // capacity or usage, a repeated item or resource id, a group that lists an item twice or has
    // bounds outside 0 <= min <= max <= size, an item both mandatory and forbidden, or a selection
    // outside -1..1.
    static void prepare(KnapsackProblem& problem);
};

}  // namespace ks

#endif  // KS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
