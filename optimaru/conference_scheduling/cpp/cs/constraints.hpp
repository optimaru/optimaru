#ifndef CS_CONSTRAINTS_HPP
#define CS_CONSTRAINTS_HPP

// The default constraints: one component per *_cost.hpp below score/constraint/, in the order of
// the file names. To add one, add a file: scripts/catalog.py writes the list at every build. What
// the components share is in common.hpp.

#include "cs/catalog/constraints.hpp"
#include "cs/score/constraint/common.hpp"

namespace cs {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("audienceLevelDiversityCost", 2)
//         .soft("roomConflictCost")
//         .drop("audienceTypeDiversityCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    return optimaru::default_assembly_of<ConstraintAssembly, CatalogConstraints>();
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace cs

#endif  // CS_CONSTRAINTS_HPP
