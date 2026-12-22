#ifndef PDP_CONSTRAINTS_HPP
#define PDP_CONSTRAINTS_HPP

// ---------------------------------------------------------------------------
// Constraint components — umbrella header
// ---------------------------------------------------------------------------
// One component per file under score/constraint/, named after its struct
// (VehicleCapacityCost -> score/constraint/vehicle_capacity_cost.hpp); common.hpp
// holds what all of them need (the calculator aliases, the route chain walk
// and the request-coupling global base) and carries the pattern's
// documentation, and route_geometry.hpp the enclosing-circle helpers.
//
// Adding a component is a file plus an include here (and an `emplace` in
// defaultConstraints() below when it belongs to the default assembly).

#include <stdexcept>

#include "pdp/score/constraint/common.hpp"
#include "pdp/score/constraint/enclosing_circle_radius_cost.hpp"
#include "pdp/score/constraint/latency_cost.hpp"
#include "pdp/score/constraint/max_end_time_cost.hpp"
#include "pdp/score/constraint/max_route_duration_cost.hpp"
#include "pdp/score/constraint/max_route_radius_cost.hpp"
#include "pdp/score/constraint/max_stops_cost.hpp"
#include "pdp/score/constraint/max_travel_time_cost.hpp"
#include "pdp/score/constraint/min_capacity_utilization_cost.hpp"
#include "pdp/score/constraint/paired_request_cost.hpp"
#include "pdp/score/constraint/pickup_before_dropoff_cost.hpp"
#include "pdp/score/constraint/pinned_stops_cost.hpp"
#include "pdp/score/constraint/request_group_cost.hpp"
#include "pdp/score/constraint/profile_forbidden_request_cost.hpp"
#include "pdp/score/constraint/profile_preferred_request_cost.hpp"
#include "pdp/score/constraint/profile_request_table.hpp"
#include "pdp/score/constraint/required_vehicle_cost.hpp"
#include "pdp/score/constraint/route_duration_cost.hpp"
#include "pdp/score/constraint/same_vehicle_cost.hpp"
#include "pdp/score/constraint/squared_order_age_cost.hpp"
#include "pdp/score/constraint/travel_distance_cost.hpp"
#include "pdp/score/constraint/travel_time_cost.hpp"
#include "pdp/score/constraint/unassigned_requests_cost.hpp"
#include "pdp/score/constraint/vehicle_capacity_cost.hpp"
#include "pdp/score/constraint/vehicle_fixed_cost.hpp"
#include "pdp/score/constraint/vehicle_max_end_time_cost.hpp"

namespace pdp {

// ---------------------------------------------------------------------------
// Standard assembly
// ---------------------------------------------------------------------------
// The full constraint set, every component at its own defaults
// (kDefaultWeight / kDefaultLevel in its header):
//
//   pairedRequestCost            hard, weight 1000
//   sameVehicleCost              hard, weight 1000
//   pickupBeforeDropoffCost      hard, weight 1000
//   requestGroupCost             hard, weight 1000
//   vehicleCapacityCost          hard, weight 1
//   maxEndTimeCost               hard, weight 1
//   unassignedRequestsCost       medium, weight 1 (folded into soft x 10^9)
//   travelTimeCost               soft, weight 1
//   maxTravelTimeCost            hard, weight 1   (0 while the vehicle
//   maxRouteDurationCost         hard, weight 1    leaves the limit at 0)
//   vehicleMaxEndTimeCost        hard, weight 1
//   maxStopsCost                 hard, weight 1
//   maxRouteRadiusCost           hard, weight 1
//   enclosingCircleRadiusCost    soft, weight 0   (opt-in)
//   minCapacityUtilizationCost   soft, weight 1
//   routeDurationCost            soft, weight 0   (opt-in)
//   latencyCost                  soft, weight 0   (opt-in)
//   squaredOrderAgeCost          soft, weight 0   (opt-in)
//   vehicleFixedCost             soft, weight 1
//   pinnedStopsCost              hard, weight 1e12
//   requiredVehicleCost          hard, weight 1000
//   profileForbiddenRequestCost  hard, weight 1000 (always on, see below)
//   profilePreferredRequestCost  soft, weight 300
//
// On a plan that sets no route policy, pins nothing, binds no request,
// groups none and has no profile request lists, this assembly scores bit-for-bit like
// ScoreCalculator::score (both read the same kDefaultWeight constants). It is also the domain's
// constraint catalog: constraint_info() reads the defaults off it, so they live in the component
// constructors and nowhere else.
//
// `defaultConstraints()` hands the whole set back as a ConstraintAssembly,
// so a caller states only what differs from it:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("travelTimeCost", 2)
//         .drop("pairedRequestCost")
//         .into(calc);
//
// `addDefaultConstraints(calc)` is the same set poured straight into a
// calculator, for callers that change nothing.
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<PairedRequestCost>();
    assembly.emplace<SameVehicleCost>();
    assembly.emplace<PickupBeforeDropoffCost>();
    assembly.emplace<RequestGroupCost>();
    assembly.emplace<VehicleCapacityCost>();
    assembly.emplace<MaxEndTimeCost>();
    assembly.emplace<UnassignedRequestsCost>();
    assembly.emplace<TravelTimeCost>();
    assembly.emplace<TravelDistanceCost>();
    assembly.emplace<MaxTravelTimeCost>();
    assembly.emplace<MaxRouteDurationCost>();
    assembly.emplace<VehicleMaxEndTimeCost>();
    assembly.emplace<MaxStopsCost>();
    assembly.emplace<MaxRouteRadiusCost>();
    assembly.emplace<EnclosingCircleRadiusCost>();
    assembly.emplace<MinCapacityUtilizationCost>();
    assembly.emplace<RouteDurationCost>();
    assembly.emplace<LatencyCost>();
    assembly.emplace<SquaredOrderAgeCost>();
    assembly.emplace<VehicleFixedCost>();
    assembly.emplace<PinnedStopsCost>();
    assembly.emplace<RequiredVehicleCost>();
    assembly.emplace<ProfileForbiddenRequestCost>();
    assembly.emplace<ProfilePreferredRequestCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

// Whether some instance of profileForbiddenRequestCost in the assembly scores it as the
// rule it is: hard, at a weight above 0.
inline bool enforcesForbiddenRequests(const ConstraintAssembly& assembly) {
    for (std::size_t instance = 0;; ++instance) {
        const optimaru::ConstraintMetadata* found =
                assembly.find("profileForbiddenRequestCost", instance);
        if (found == nullptr) return false;
        if (found->level == optimaru::Level::Hard && found->weight > 0.0) return true;
    }
}

// profileForbiddenRequestCost is always on: on a plan with forbidden requests, a selection that
// holds no hard instance of it at a weight above 0 gets one at its defaults,
// beside whatever instance the selection does hold (a soft or weight-0 pick
// still scores as picked, but no longer switches the rule off). A forbidden
// request is no preference to weigh but a job the vehicle cannot do. On a plan
// without forbidden requests nothing is added. constraint_costs() and every
// solve of the Python bindings run this. The instance comes after the
// selection's own, so constraint_costs() keys it "<name>#<k+1>" when the
// selection holds k (just "<name>" when none): the Python score() reads that
// key to append the same instance (with_always_on in optimaru/_constraint.py),
// so keep the two in step.
inline void addAlwaysOnConstraints(ConstraintAssembly& assembly, const PdpRoutePlan& plan) {
    if (plan.hasForbiddenRequests() && !enforcesForbiddenRequests(assembly))
        assembly.emplace_instance<ProfileForbiddenRequestCost>();
}

// A caller's selection as every solve scores it: addAlwaysOnConstraints, and
// a plan that prefers requests needs profilePreferredRequestCost in the selection, the only
// cost that reads those lists: without it they would be silently ignored, so
// that throws std::invalid_argument.
inline ConstraintAssembly withAlwaysOnConstraints(ConstraintAssembly assembly,
                                                  const PdpRoutePlan& plan) {
    addAlwaysOnConstraints(assembly, plan);
    if (!assembly.contains("profilePreferredRequestCost") && plan.hasPreferredRequests())
        throw std::invalid_argument(
                "a vehicle's profile has preferred requests, but the constraints leave out "
                "profile_preferred_request_cost, the cost that scores them: add it, or leave the "
                "preferred requests out");
    return assembly;
}

}  // namespace pdp

#endif  // PDP_CONSTRAINTS_HPP
