#ifndef VRP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define VRP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "vrp/model/domain.hpp"

namespace vrp {

// The full recompute of five constraints, for the tests and the demo: solves score on the assembly
// in vrp/constraints.hpp.
//
//   hard   vehicleCapacityCost    route demand over capacity
//   hard   maxEndTimeCost         late minutes, rounded up per visit
//   hard   vehicleMaxEndTimeCost  seconds a route ends after Vehicle::maxEndTime
//   medium unassignedVisitsCost   penalty minutes of the unassigned visits
//   soft   travelTimeCost         driving seconds
//
// at their default weights. Equals the default assembly on a plan that uses none of the other
// constraints' inputs. updateShadowVariables is the one part a solve calls.
class ScoreCalculator {
public:
    // Writes the derived fields (Visit::vehicleIndex and arrivalTime, the break fields) from the
    // routes. Call it after changing a route.
    static void updateShadowVariables(VehicleRoutePlan& plan);

    // Recomputes the derived fields and the score, also stored in plan.score.
    static Score score(VehicleRoutePlan& plan);

private:
    // A positive number of seconds in whole minutes, rounded up.
    static std::int64_t ceilToMinutes(Seconds seconds);
};

}  // namespace vrp

#endif  // VRP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
