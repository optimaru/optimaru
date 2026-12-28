#ifndef PDP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define PDP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "pdp/model/domain.hpp"

namespace pdp {

// The full recompute of seven constraints, the reference of the tests: solves and calculateScore()
// (pdp/solver.hpp) score on the assembly in pdp/constraints.hpp.
//
//   hard   pairedRequestCost        half routed requests (x1000)
//   hard   sameVehicleCost          requests split over two vehicles (x1000)
//   hard   pickupBeforeDropoffCost  requests dropped off before the pickup (x1000)
//   hard   vehicleCapacityCost      load above the capacity after each stop
//   hard   maxEndTimeCost           late minutes, rounded up per stop
//   medium unassignedRequestsCost   service minutes of the unassigned requests, at least 1 each
//   soft   travelTimeCost           driving seconds
//
// at their default weights. Equals the default assembly on a plan that uses none of the other
// constraints' inputs.
class ScoreCalculator {
public:
    // The default weight of pairedRequestCost, sameVehicleCost, pickupBeforeDropoffCost,
    // requiredVehicleCost, requestGroupCost and profileForbiddenRequestCost. One violation weighs
    // as much as 1000 minutes of lateness, so the search repairs broken requests before late stops.
    static constexpr std::int64_t kCouplingPenalty = 1000;
    // The default weight of pinnedStopsCost, far above what the other hard constraints total on
    // real input (1e12 minutes of lateness), so no solve gives up a pinned stop.
    static constexpr std::int64_t kPinnedPenalty = 1'000'000'000'000;

    // Writes the derived fields (Node::vehicleIndex, arrivalTime) from the routes.
    static void updateShadowVariables(PdpRoutePlan& plan);

    // Recomputes the derived fields and the score, also stored in plan.score.
    static Score score(PdpRoutePlan& plan);

    // A positive number of seconds in whole minutes, rounded up.
    static std::int64_t ceilToMinutes(Seconds seconds) {
        return seconds <= 0 ? 0 : (seconds + 59) / 60;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
