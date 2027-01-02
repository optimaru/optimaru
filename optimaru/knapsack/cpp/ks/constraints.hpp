#ifndef KS_CONSTRAINTS_HPP
#define KS_CONSTRAINTS_HPP

// The default constraints: one component per *_cost.hpp below score/constraint/, in the order of
// the file names. To add one, add a file: scripts/catalog.py writes the list at every build. What
// the components share is in common.hpp.

#include "ks/catalog/constraints.hpp"
#include "ks/score/constraint/common.hpp"

namespace ks {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("resourceCapacityCost", 4)
//         .soft("forbiddenItemsCost")
//         .drop("itemDependencyCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    return optimaru::default_assembly_of<ConstraintAssembly, CatalogConstraints>();
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace ks

#endif  // KS_CONSTRAINTS_HPP
