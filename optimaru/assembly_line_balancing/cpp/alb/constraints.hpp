#ifndef ALB_CONSTRAINTS_HPP
#define ALB_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in forEachDefaultConstraint() below.

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "alb/score/constraint/common.hpp"
#include "alb/score/constraint/different_station_pairs_cost.hpp"
#include "alb/score/constraint/fixed_task_stations_cost.hpp"
#include "alb/score/constraint/forbidden_task_stations_cost.hpp"
#include "alb/score/constraint/max_stations_cost.hpp"
#include "alb/score/constraint/same_station_groups_cost.hpp"
#include "alb/score/constraint/station_capacity_cost.hpp"
#include "alb/score/constraint/task_precedence_cost.hpp"
#include "alb/score/constraint/task_station_bounds_cost.hpp"
#include "alb/score/constraint/used_stations_cost.hpp"
#include "alb/score/constraint/workload_imbalance_cost.hpp"

namespace alb {

// Calls `visit` with every default constraint, in catalog order. defaultConstraints() and
// catalogNames() are both built from it, because an assembly lists its unit constraints before its
// globals and the catalog mixes them. Change single defaults by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("workloadImbalanceCost", 1)
//         .soft("maxStationsCost")
//         .into(calc);
template <typename Visit>
void forEachDefaultConstraint(Visit&& visit) {
    visit(std::make_unique<StationCapacityCost>());
    visit(std::make_unique<TaskPrecedenceCost>());
    visit(std::make_unique<MaxStationsCost>());
    visit(std::make_unique<TaskStationBoundsCost>());
    visit(std::make_unique<FixedTaskStationsCost>());
    visit(std::make_unique<ForbiddenTaskStationsCost>());
    visit(std::make_unique<SameStationGroupsCost>());
    visit(std::make_unique<DifferentStationPairsCost>());
    visit(std::make_unique<UsedStationsCost>());
    visit(std::make_unique<WorkloadImbalanceCost>());
}

inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    forEachDefaultConstraint([&assembly](auto component) { assembly.add(std::move(component)); });
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

// The names of the default set, in catalog order.
inline std::vector<std::string> catalogNames() {
    std::vector<std::string> names;
    forEachDefaultConstraint([&names](auto component) { names.push_back(component->name); });
    return names;
}

// The rows of constraint_info(), in catalog order.
inline std::vector<optimaru::ConstraintInfo> catalogRows() {
    const std::vector<optimaru::ConstraintInfo> rows = defaultConstraints().info();
    std::vector<optimaru::ConstraintInfo> ordered;
    ordered.reserve(rows.size());
    for (const std::string& name : catalogNames()) {
        for (const optimaru::ConstraintInfo& row : rows) {
            if (row.name == name) ordered.push_back(row);
        }
    }
    return ordered;
}

}  // namespace alb

#endif  // ALB_CONSTRAINTS_HPP
