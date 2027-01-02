#ifndef QAP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define QAP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "qap/model/domain.hpp"

namespace qap {

// What the constraints need: the checks and the caches. And the default score.
class ScoreCalculator {
public:
    // The score of the default constraints, from nothing. Stored in problem.score too. An
    // unassigned facility adds nothing itself, but a location fixed to it counts 1.
    static Score score(QuadraticAssignmentProblem& problem);

    // Checks the facts and builds the caches, unless `prepared` is set. Throws
    // std::invalid_argument on a repeated facility or location id, different numbers of facilities
    // and locations, a matrix of the wrong size, an index out of range, a location fixed twice, or
    // a negative demand or capacity; std::overflow_error when the objectives could overflow int64.
    static void prepare(QuadraticAssignmentProblem& problem);
};

}  // namespace qap

#endif  // QAP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
