#ifndef FL_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define FL_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "fl/model/domain.hpp"

namespace fl {

// The full recompute: the final score of a default solve, and what the tests check the default
// assembly against. Unassigned consumers (facility == -1) contribute nothing.
//
//   facilityCapacityCost      per used facility, max(0, demand - capacity)
//   facilitySetupCost         per used facility, its setup cost
//   distanceFromFacilityCost  per consumer, llround(meters x distanceWeight)
class ScoreCalculator {
public:
    static Score score(FacilityLocationProblem& problem);

    // Checks the problem and builds the distance matrices (only while
    // FacilityLocationProblem::prepared is false; the assignment is checked on every call). Must
    // run before scoring; score() and solve() call it.
    static void prepare(FacilityLocationProblem& problem);
};

}  // namespace fl

#endif  // FL_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
