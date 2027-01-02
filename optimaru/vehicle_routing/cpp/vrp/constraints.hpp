#ifndef VRP_CONSTRAINTS_HPP
#define VRP_CONSTRAINTS_HPP

// The default constraints: one component per *_cost.hpp below score/constraint/, in the order of
// the file names. To add one, add a file: scripts/catalog.py writes the list at every build. What
// the components share is in common.hpp.

#include <stdexcept>

#include "vrp/catalog/constraints.hpp"
#include "vrp/score/constraint/common.hpp"
#include "vrp/score/constraint/late_curve.hpp"

namespace vrp {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly, which lists the unit constraints before the globals. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("unassignedVisitsCost", 2)
//         .drop("travelTimeCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    return optimaru::default_assembly_of<ConstraintAssembly, CatalogConstraints>();
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

// Whether the assembly holds a hard instance of profileForbiddenVisitCost at a weight above 0.
inline bool enforcesForbiddenVisits(const ConstraintAssembly& assembly) {
    for (std::size_t instance = 0;; ++instance) {
        const optimaru::ConstraintMetadata* found =
                assembly.find("profileForbiddenVisitCost", instance);
        if (found == nullptr) return false;
        if (found->level == optimaru::Level::Hard && found->weight > 0.0) return true;
    }
}

// profileForbiddenVisitCost is always on: a plan with forbidden visits gets an instance at its
// defaults unless the assembly holds a hard one at a weight above 0. The instance comes last, so
// constraint_costs() gives it the key "<name>#<k+1>" when the assembly holds k. The Python score()
// reads that key (with_always_on in optimaru/_constraint.py): keep the two in step.
inline void addAlwaysOnConstraints(ConstraintAssembly& assembly, const VehicleRoutePlan& plan) {
    if (plan.hasForbiddenVisits() && !enforcesForbiddenVisits(assembly))
        assembly.emplace_instance<ProfileForbiddenVisitCost>();
}

// The caller's assembly as every solve scores it: with addAlwaysOnConstraints(). Throws
// std::invalid_argument when the plan has preferred visits and the assembly no
// profilePreferredVisitCost, which would ignore them.
inline ConstraintAssembly withAlwaysOnConstraints(ConstraintAssembly assembly,
                                                  const VehicleRoutePlan& plan) {
    addAlwaysOnConstraints(assembly, plan);
    if (!assembly.contains("profilePreferredVisitCost") && plan.hasPreferredVisits())
        throw std::invalid_argument(
                "a vehicle's profile has preferred visits, but the constraints leave out "
                "profile_preferred_visit_cost, the cost that scores them: add it, or leave the "
                "preferred visits out");
    return assembly;
}

}  // namespace vrp

#endif  // VRP_CONSTRAINTS_HPP
