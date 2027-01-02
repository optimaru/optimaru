#ifndef ES_CONSTRAINTS_HPP
#define ES_CONSTRAINTS_HPP

// The constraints: one component per *_cost.hpp below score/constraint/, in the order of the file
// names. To add one, add a file: scripts/catalog.py writes the list at every build. What the
// components share is in common.hpp.

#include "es/catalog/constraints.hpp"
#include "es/score/constraint/assignment_delta_group.hpp"
#include "es/score/constraint/common.hpp"
#include "es/score/constraint/scoped_unit.hpp"

namespace es {

// The default constraints, each with its own defaults: every component that does not say
// kInDefaults = false. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints().weight("undesiredDayCost", 5).soft("minRestCost").into(calc);
inline ConstraintAssembly defaultConstraints() {
    return optimaru::default_assembly_of<ConstraintAssembly, CatalogConstraints>();
}

inline void addDefaultConstraints(DecomposedCalculator& calc) { defaultConstraints().into(calc); }

// Every component once, at its defaults. constraint_info() reads the catalog off this: the default
// constraints, then the others.
inline ConstraintAssembly catalogConstraints() {
    return optimaru::assembly_of<ConstraintAssembly, CatalogConstraints>();
}

}  // namespace es

#endif  // ES_CONSTRAINTS_HPP
