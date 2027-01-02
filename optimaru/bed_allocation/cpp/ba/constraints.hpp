#ifndef BA_CONSTRAINTS_HPP
#define BA_CONSTRAINTS_HPP

// The default constraints: one component per *_cost.hpp below score/constraint/, in the order of
// the file names. To add one, add a file: scripts/catalog.py writes the list at every build. What
// the components share is in common.hpp.

#include "ba/catalog/constraints.hpp"
#include "ba/score/constraint/common.hpp"

namespace ba {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly, which lists the global mixedGenderRoomCost last. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("unassignedStaysCost", 2)      // 2 medium per night
//         .drop("departmentMaxAgeCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    return optimaru::default_assembly_of<ConstraintAssembly, CatalogConstraints>();
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace ba

#endif  // BA_CONSTRAINTS_HPP
