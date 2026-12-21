#ifndef VRP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define VRP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "vrp/model/domain.hpp"

namespace vrp {

// The four core constraints, and the vehicle's own deadline:
//
//   HARD   vehicleCapacityCost    route demand over capacity
//   HARD   maxEndTimeCost         time-window lateness, in whole minutes
//   HARD   vehicleMaxEndTimeCost  seconds a route ends after Vehicle::maxEndTime
//                                 (0 on a vehicle without one)
//   MEDIUM unassignedVisitsCost   penalty minutes of the unrouted visits
//                                 (folded into soft x 10^9 by toEngineScore)
//   SOFT   travelTimeCost         total driving seconds
//
// each at its component's kDefaultWeight (vrp/score/constraint/*.hpp). The other
// route-policy and opt-in components of the default assembly cost 0 on a
// plan that sets none of their parameters, which is when the assembly and
// this calculator agree bit for bit (a vehicle's maxEndTime may be set).
//
// This recomputes the full score from the current vehicle routes. It is a
// reference only, for the tests and the demo (main.cpp): the search and every
// solve score on the constraint assembly (vrp/constraints.hpp).
// updateShadowVariables is the one part every solve calls.
class ScoreCalculator {
public:
    // Recomputes every visit's derived fields (vehicleIndex, arrivalTime)
    // from the current vehicle.visitIndices lists. Must be called before
    // score whenever routes change.
    static void updateShadowVariables(VehicleRoutePlan& plan);

    // Recomputes the derived fields, then the Score, storing it in
    // plan.score and returning it.
    static Score score(VehicleRoutePlan& plan);

private:
    // Ceil of a positive second-count to whole minutes, matching
    // Visit.roundDurationToNextOrEqualMinutes.
    static std::int64_t ceilToMinutes(Seconds seconds);
};

}  // namespace vrp

#endif  // VRP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
