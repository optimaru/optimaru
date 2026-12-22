#ifndef FL_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define FL_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "fl/model/domain.hpp"

namespace fl {

// The facility-location score as one function.
//
// score does a full recompute: the reference the default constraint assembly
// is checked against, the final score of a default solve and calculate_score.
//
// Constraints (Score), the default assembly of fl/constraints.hpp at
// the components' kDefaultWeight:
//   hard 1. facilityCapacityCost       -(usedDemand - capacity) per used
//                                      facility whose assigned demand exceeds
//                                      its capacity (only facilities with
//                                      >= 1 consumer count)
//   soft 2. facilitySetupCost          -2 * setupCost per facility serving at
//                                      least one consumer
//   soft 3. distanceFromFacilityCost   -6 * meters per assigned consumer
// Unassigned consumers (facility == -1) contribute nothing: the construction
// heuristic scores partially initialized solutions.
class ScoreCalculator {
public:
    static Score score(FacilityLocationProblem& problem);

    // Precomputes the consumer->facility distance matrix so scoring reads
    // are O(1) integer lookups. Idempotent (guarded by
    // FacilityLocationProblem::prepared). Must run before scoring;
    // score/solve call it.
    static void prepare(FacilityLocationProblem& problem);
};

}  // namespace fl

#endif  // FL_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
