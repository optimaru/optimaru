#ifndef QAP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define QAP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>
#include <vector>

#include "qap/model/domain.hpp"

namespace qap {

// The full recompute: the final score of a default solve, and what the tests and ScoreChecks::Full
// check the default assembly against.
//
//   pinnedAssignmentsCost     fixed locations without their facility
//   forbiddenAssignmentsCost  facilities at a location forbidden to them
//   locationCapacityCost      demand above each capacity
//   assignmentCost            summed direct costs
//   flowDistanceCost          summed flows[a][b] * distances[loc a][loc b]
//
// An unassigned facility adds nothing itself, but a location fixed to it counts 1.
class ScoreCalculator {
public:
    // The raw cost of every default constraint, before weight and level.
    struct RawCosts {
        std::int64_t pinnedAssignmentsCost = 0;
        std::int64_t forbiddenAssignmentsCost = 0;
        std::int64_t locationCapacityCost = 0;
        std::int64_t assignmentCost = 0;
        std::int64_t flowDistanceCost = 0;
    };

    // The score at the default weights, also stored in problem.score. Prepares the problem first.
    static Score score(QuadraticAssignmentProblem& problem);

    // The raw costs. Prepares the problem first.
    static RawCosts rawCosts(QuadraticAssignmentProblem& problem);

    // Checks the facts and builds the caches, unless `prepared` is set. Throws
    // std::invalid_argument on a repeated facility or location id, different numbers of facilities
    // and locations, a matrix of the wrong size, an index out of range, a location fixed twice, or
    // a negative demand or capacity; std::overflow_error when the objectives could overflow int64.
    static void prepare(QuadraticAssignmentProblem& problem);
};

}  // namespace qap

#endif  // QAP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
