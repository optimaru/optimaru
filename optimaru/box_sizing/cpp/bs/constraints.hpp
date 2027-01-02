#ifndef BS_CONSTRAINTS_HPP
#define BS_CONSTRAINTS_HPP

// The default constraints: one component per *_cost.hpp below score/constraint/, in the order of
// the file names. To add one, add a file: scripts/catalog.py writes the list at every build. What
// the components share is in common.hpp.

#include "bs/catalog/constraints.hpp"
#include "bs/score/constraint/common.hpp"

namespace bs {

// The default constraints, each with its own defaults, the unit constraints before the globals.
// constraint_info() reads the catalog off this assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("boxTypeCost", 50000)
//         .drop("boxCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    return optimaru::default_assembly_of<ConstraintAssembly, CatalogConstraints>();
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace bs

#endif  // BS_CONSTRAINTS_HPP
