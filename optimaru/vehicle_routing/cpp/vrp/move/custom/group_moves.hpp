#ifndef VRP_MOVE_CUSTOM_GROUP_MOVES_HPP
#define VRP_MOVE_CUSTOM_GROUP_MOVES_HPP

#include <memory>
#include <vector>

#include "optimaru/move/custom/operators.hpp"
#include "vrp/model/domain.hpp"
#include "vrp/move/custom/visit_insertion.hpp"

namespace vrp {

// Moves that take a visit group (Visit::groupIndex) as one unit. The engine's moves carry one visit
// or a run of one route, so moving a group with them goes through infeasible split states. Here the
// visits of a group leave their routes together and go back on one vehicle, each at its cheapest
// feasible slot in an order that respects Visit::afterVisitIndices (visit_insertion.hpp), or stay
// unassigned together.
//
// groupRuinRecreate takes one group out, alone or with units of nearby stops or other random
// groups, and puts them back, larger units first. Unassigned groups join the reinsertion, which is
// how they get routed.
//
// The operators read only the plan, never the objective, so they work with any calculator.
// Registered only for a plan with a group of two or more visits.
struct GroupMoveSettings {
    bool ruinRecreate = true;
    // The most visits taken out beside the first group (>= 0).
    int ruinMaxVisits = 30;
};

// The operators the settings turn on, for optimaru::Solver::add_move_operator. `groups` must come
// from the same plan. They share one workspace with the state of the solve: make a new set for
// every engine solve, and never share one between threads.
std::vector<std::unique_ptr<optimaru::MoveOperator<VehicleRoutePlan>>> makeGroupMoves(
        const GroupMoveSettings& settings, std::shared_ptr<const VisitGroups> groups);

// Places the groups that are not on a route as a whole: on the vehicle that already has most of the
// group, or else on the one with the least added driving. A group no vehicle takes becomes
// unassigned, whole. Visits the caller routed or put in the unassigned list stay there; when the
// rest of their group does not fit beside them it is unassigned, and the group starts split. Visits
// in no group are left to the engine's construction.
void constructGroups(VehicleRoutePlan& plan, const VisitGroups& groups);

}  // namespace vrp

#endif  // VRP_MOVE_CUSTOM_GROUP_MOVES_HPP
