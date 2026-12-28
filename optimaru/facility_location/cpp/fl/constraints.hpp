#ifndef FL_CONSTRAINTS_HPP
#define FL_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "fl/score/constraint/common.hpp"
#include "fl/score/constraint/distance_from_facility_cost.hpp"
#include "fl/score/constraint/facility_capacity_cost.hpp"
#include "fl/score/constraint/facility_setup_cost.hpp"

namespace fl {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("facilitySetupCost", 4)
//         .soft("facilityCapacityCost")
//         .drop("distanceFromFacilityCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<FacilityCapacityCost>();
    assembly.emplace<FacilitySetupCost>();
    assembly.emplace<DistanceFromFacilityCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace fl

#endif  // FL_CONSTRAINTS_HPP
