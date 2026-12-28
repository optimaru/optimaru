#ifndef VRP_CONSTRAINTS_HPP
#define VRP_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include <stdexcept>

#include "vrp/score/constraint/backhaul_order_cost.hpp"
#include "vrp/score/constraint/common.hpp"
#include "vrp/score/constraint/enclosing_circle_radius_cost.hpp"
#include "vrp/score/constraint/latency_cost.hpp"
#include "vrp/score/constraint/late_curve_cost.hpp"
#include "vrp/score/constraint/max_end_time_cost.hpp"
#include "vrp/score/constraint/max_route_duration_cost.hpp"
#include "vrp/score/constraint/max_route_radius_cost.hpp"
#include "vrp/score/constraint/max_stops_cost.hpp"
#include "vrp/score/constraint/max_travel_time_cost.hpp"
#include "vrp/score/constraint/min_capacity_utilization_cost.hpp"
#include "vrp/score/constraint/profile_forbidden_visit_cost.hpp"
#include "vrp/score/constraint/profile_preferred_visit_cost.hpp"
#include "vrp/score/constraint/profile_visit_table.hpp"
#include "vrp/score/constraint/route_duration_cost.hpp"
#include "vrp/score/constraint/route_geometry.hpp"
#include "vrp/score/constraint/route_sums.hpp"
#include "vrp/score/constraint/travel_distance_cost.hpp"
#include "vrp/score/constraint/travel_time_cost.hpp"
#include "vrp/score/constraint/unassigned_visits_cost.hpp"
#include "vrp/score/constraint/vehicle_break_cost.hpp"
#include "vrp/score/constraint/vehicle_capacities_cost.hpp"
#include "vrp/score/constraint/vehicle_capacity_cost.hpp"
#include "vrp/score/constraint/vehicle_fixed_cost.hpp"
#include "vrp/score/constraint/vehicle_max_end_time_cost.hpp"
#include "vrp/score/constraint/visit_group_cost.hpp"
#include "vrp/score/constraint/visit_order_cost.hpp"

namespace vrp {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly, which lists the unit constraints before the globals. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("unassignedVisitsCost", 2)
//         .drop("travelTimeCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<VehicleCapacityCost>();
    assembly.emplace<VehicleCapacitiesCost>();
    assembly.emplace<MaxEndTimeCost>();
    assembly.emplace<VehicleBreakCost>();
    assembly.emplace<VisitGroupCost>();
    assembly.emplace<UnassignedVisitsCost>();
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
    assembly.emplace<VehicleFixedCost>();
    assembly.emplace<VisitOrderCost>();
    assembly.emplace<BackhaulOrderCost>();
    assembly.emplace<ProfileForbiddenVisitCost>();
    assembly.emplace<ProfilePreferredVisitCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

// Whether the assembly holds a hard instance of profileForbiddenVisitCost at a weight above 0.
inline bool enforcesForbiddenVisits(const ConstraintAssembly& assembly) {
    for (std::size_t instance = 0;; ++instance) {
        const optimaru::ConstraintMetadata* found =
                assembly.find("profileForbiddenVisitCost", instance);
        if (found == nullptr) return false;
        if (found->level == optimaru::Level::Hard && found->weight > 0.0) return true;
    }
}

// profileForbiddenVisitCost is always on: a plan with forbidden visits gets an instance at its
// defaults unless the assembly holds a hard one at a weight above 0. The instance comes last, so
// constraint_costs() gives it the key "<name>#<k+1>" when the assembly holds k. The Python score()
// reads that key (with_always_on in optimaru/_constraint.py): keep the two in step.
inline void addAlwaysOnConstraints(ConstraintAssembly& assembly, const VehicleRoutePlan& plan) {
    if (plan.hasForbiddenVisits() && !enforcesForbiddenVisits(assembly))
        assembly.emplace_instance<ProfileForbiddenVisitCost>();
}

// The caller's assembly as every solve scores it: with addAlwaysOnConstraints(). Throws
// std::invalid_argument when the plan has preferred visits and the assembly no
// profilePreferredVisitCost, which would ignore them.
inline ConstraintAssembly withAlwaysOnConstraints(ConstraintAssembly assembly,
                                                  const VehicleRoutePlan& plan) {
    addAlwaysOnConstraints(assembly, plan);
    if (!assembly.contains("profilePreferredVisitCost") && plan.hasPreferredVisits())
        throw std::invalid_argument(
                "a vehicle's profile has preferred visits, but the constraints leave out "
                "profile_preferred_visit_cost, the cost that scores them: add it, or leave the "
                "preferred visits out");
    return assembly;
}

}  // namespace vrp

#endif  // VRP_CONSTRAINTS_HPP
