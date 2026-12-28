#ifndef PDP_CONSTRAINTS_HPP
#define PDP_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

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

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly, which lists the unit constraints before the globals. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("travelTimeCost", 2)
//         .drop("pairedRequestCost")
//         .into(calc);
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

// Whether the assembly holds a hard instance of profileForbiddenRequestCost at a weight above 0.
inline bool enforcesForbiddenRequests(const ConstraintAssembly& assembly) {
    for (std::size_t instance = 0;; ++instance) {
        const optimaru::ConstraintMetadata* found =
                assembly.find("profileForbiddenRequestCost", instance);
        if (found == nullptr) return false;
        if (found->level == optimaru::Level::Hard && found->weight > 0.0) return true;
    }
}

// profileForbiddenRequestCost is always on: a plan with forbidden requests gets an instance at its
// defaults unless the assembly holds a hard one at a weight above 0. The instance comes last, so
// constraint_costs() gives it the key "<name>#<k+1>" when the assembly holds k. The Python score()
// reads that key (with_always_on in optimaru/_constraint.py): keep the two in step.
inline void addAlwaysOnConstraints(ConstraintAssembly& assembly, const PdpRoutePlan& plan) {
    if (plan.hasForbiddenRequests() && !enforcesForbiddenRequests(assembly))
        assembly.emplace_instance<ProfileForbiddenRequestCost>();
}

// The caller's assembly as every solve scores it: with addAlwaysOnConstraints(). Throws
// std::invalid_argument when the plan has preferred requests and the assembly no
// profilePreferredRequestCost, which would ignore them.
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
