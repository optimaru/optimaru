#ifndef FAB_CONSTRAINTS_HPP
#define FAB_CONSTRAINTS_HPP

// The default constraints: one component per *_cost.hpp below score/constraint/, in the order of
// the file names. To add one, add a file: scripts/catalog.py writes the list at every build. What
// the components share is in common.hpp.

#include "fab/catalog/constraints.hpp"
#include "fab/score/constraint/common.hpp"

namespace fab {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("weightedTardinessCost", 4)
//         .soft("maxQueueTimeCost")
//         .drop("makespanCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    return optimaru::default_assembly_of<ConstraintAssembly, CatalogConstraints>();
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

template <typename Component>
std::size_t termOf() {
    return CatalogConstraints::index_of<Component>();
}

// Calls visit(tag, term) for every constraint that prices per `kPer`. Its component is
// decltype(tag)::type.
template <Per kPer, typename Visit>
void forEachPer(Visit&& visit) {
    CatalogConstraints::for_each([&](auto tag) {
        using Component = typename decltype(tag)::type;
        if constexpr (Component::kPer == kPer) visit(tag, termOf<Component>());
    });
}

}  // namespace fab

#endif  // FAB_CONSTRAINTS_HPP
