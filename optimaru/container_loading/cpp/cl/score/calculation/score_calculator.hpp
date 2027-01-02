#ifndef CL_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define CL_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "cl/model/domain.hpp"

namespace cl {

// The checks and tables of a problem, the derived fields and the default score. An item in no list
// costs nothing: the engine scores partial solutions while it constructs.
class ScoreCalculator {
public:
    // Checks the problem and builds what the decoder and the costs read. Every solve and scoring
    // call runs it; idempotent. Throws std::invalid_argument naming what is wrong.
    static void prepare(ContainerLoadingProblem& problem);

    // Decodes every container and writes the derived fields of the items and containers.
    static void updateDerived(ContainerLoadingProblem& problem);

    // prepare + updateDerived + the score of the default constraints, from nothing. Stored in
    // problem.score too.
    static Score score(ContainerLoadingProblem& problem);
};

}  // namespace cl

#endif  // CL_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
