#ifndef PJS_CONSTRAINTS_HPP
#define PJS_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "pjs/score/constraint/common.hpp"
#include "pjs/score/constraint/makespan_cost.hpp"
#include "pjs/score/constraint/non_renewable_resource_capacity_cost.hpp"
#include "pjs/score/constraint/project_delay_cost.hpp"
#include "pjs/score/constraint/renewable_resource_capacity_cost.hpp"

namespace pjs {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("nonRenewableResourceCapacityCost", 2)
//         .drop("renewableResourceCapacityCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<NonRenewableResourceCapacityCost>();
    assembly.emplace<RenewableResourceCapacityCost>();
    assembly.emplace<ProjectDelayCost>();
    assembly.emplace<MakespanCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace pjs

#endif  // PJS_CONSTRAINTS_HPP
