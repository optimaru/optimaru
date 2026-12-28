#ifndef BA_CONSTRAINTS_HPP
#define BA_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "ba/score/constraint/bed_conflict_cost.hpp"
#include "ba/score/constraint/common.hpp"
#include "ba/score/constraint/department_max_age_cost.hpp"
#include "ba/score/constraint/department_min_age_cost.hpp"
#include "ba/score/constraint/department_specialty_cost.hpp"
#include "ba/score/constraint/department_specialty_priority_cost.hpp"
#include "ba/score/constraint/female_in_male_room_cost.hpp"
#include "ba/score/constraint/male_in_female_room_cost.hpp"
#include "ba/score/constraint/mixed_gender_room_cost.hpp"
#include "ba/score/constraint/preferred_max_room_capacity_cost.hpp"
#include "ba/score/constraint/preferred_patient_equipment_cost.hpp"
#include "ba/score/constraint/required_patient_equipment_cost.hpp"
#include "ba/score/constraint/unassigned_stays_cost.hpp"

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
    ConstraintAssembly assembly;
    assembly.emplace<BedConflictCost>();
    assembly.emplace<FemaleInMaleRoomCost>();
    assembly.emplace<MaleInFemaleRoomCost>();
    assembly.emplace<MixedGenderRoomCost>();
    assembly.emplace<DepartmentMinAgeCost>();
    assembly.emplace<DepartmentMaxAgeCost>();
    assembly.emplace<RequiredPatientEquipmentCost>();
    assembly.emplace<UnassignedStaysCost>();
    assembly.emplace<PreferredMaxRoomCapacityCost>();
    assembly.emplace<DepartmentSpecialtyCost>();
    assembly.emplace<DepartmentSpecialtyPriorityCost>();
    assembly.emplace<PreferredPatientEquipmentCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace ba

#endif  // BA_CONSTRAINTS_HPP
