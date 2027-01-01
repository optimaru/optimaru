#ifndef BP_CONSTRAINTS_HPP
#define BP_CONSTRAINTS_HPP

// The default constraints: one component per file of score/constraint/, in the order of the file
// names. To add one, add a file: scripts/catalog.py writes the list at every build. What the
// components share is in common.hpp.

#include "bp/catalog/constraints.hpp"
#include "bp/score/constraint/common.hpp"

namespace bp {

// Each constraint with its own defaults. constraint_info() reads the catalog off this assembly.
// Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("usedBinsCost", 4)
//         .soft("binCapacityCost")
//         .drop("colorConflictCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    CatalogConstraints::for_each(
            [&](auto tag) { assembly.emplace<typename decltype(tag)::type>(); });
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace bp

#endif  // BP_CONSTRAINTS_HPP
