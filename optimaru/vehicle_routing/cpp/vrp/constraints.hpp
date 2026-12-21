#ifndef VRP_CONSTRAINTS_HPP
#define VRP_CONSTRAINTS_HPP

// ---------------------------------------------------------------------------
// Constraint plugins -- umbrella header
// ---------------------------------------------------------------------------
// One component per file under score/constraint/, named after its struct
// (<subject>_cost.hpp); common.hpp holds what all of them need (the calculator
// aliases and the route chain walk) and carries the pattern's documentation.
//
// Including this header still gives the whole set, so nothing that used it has
// to change. Adding a component is a file plus a line here (and a line in
// addDefaultConstraints below when it belongs to the default assembly).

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

// ---------------------------------------------------------------------------
// Standard assembly
// ---------------------------------------------------------------------------
// The full provider plus the route policies, each at its component's
// kDefaultWeight / kDefaultLevel. Solver::solve(plan) and calculateScore
// score on it. It scores bit-for-bit like the reference ScoreCalculator::score
// on a plan without route policies other than Vehicle::maxEndTime (which
// ScoreCalculator scores too), without visit groups and without profile visit
// lists (the policy, group and profile components cost 0 there, the opt-in
// objectives weigh 0); the tests hold the two to that. Units come before the globals in
// list_constraints() / constraint_info(), so visitGroupCost and unassignedVisitsCost are listed
// last.
//
// `defaultConstraints()` hands the whole set back as a ConstraintAssembly,
// so a caller states only what differs from it:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("unassignedVisitsCost", 2)
//         .drop("travelTimeCost")
//         .into(calc);
//
// `addDefaultConstraints(calc)` is the same set poured straight into a
// calculator, for callers that change nothing.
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

// Whether some instance of profileForbiddenVisitCost in the assembly scores it as the
// rule it is: hard, at a weight above 0.
inline bool enforcesForbiddenVisits(const ConstraintAssembly& assembly) {
    for (std::size_t instance = 0;; ++instance) {
        const optimaru::ConstraintMetadata* found =
                assembly.find("profileForbiddenVisitCost", instance);
        if (found == nullptr) return false;
        if (found->level == optimaru::Level::Hard && found->weight > 0.0) return true;
    }
}

// profileForbiddenVisitCost is always on: on a plan with forbidden visits, a selection that
// holds no hard instance of it at a weight above 0 gets one at its defaults,
// beside whatever instance the selection does hold (a soft or weight-0 pick
// still scores as picked, but no longer switches the rule off). A forbidden
// visit is no preference to weigh but a job the vehicle cannot do. On a plan
// without forbidden visits nothing is added. constraint_costs() and every
// solve of the Python bindings run this. The instance comes after the
// selection's own, so constraint_costs() keys it "<name>#<k+1>" when the
// selection holds k (just "<name>" when none): the Python score() reads that
// key to append the same instance (with_always_on in optimaru/_constraint.py),
// so keep the two in step.
inline void addAlwaysOnConstraints(ConstraintAssembly& assembly, const VehicleRoutePlan& plan) {
    if (plan.hasForbiddenVisits() && !enforcesForbiddenVisits(assembly))
        assembly.emplace_instance<ProfileForbiddenVisitCost>();
}

// A caller's selection as every solve scores it: addAlwaysOnConstraints, and
// a plan that prefers visits needs profilePreferredVisitCost in the selection, the only
// cost that reads those lists: without it they would be silently ignored, so
// that throws std::invalid_argument.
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
