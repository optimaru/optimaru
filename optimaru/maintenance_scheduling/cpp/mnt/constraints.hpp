#ifndef MNT_CONSTRAINTS_HPP
#define MNT_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "mnt/score/constraint/after_ideal_end_date_cost.hpp"
#include "mnt/score/constraint/before_ideal_end_date_cost.hpp"
#include "mnt/score/constraint/common.hpp"
#include "mnt/score/constraint/crew_conflict_cost.hpp"
#include "mnt/score/constraint/max_end_date_cost.hpp"
#include "mnt/score/constraint/min_start_date_cost.hpp"
#include "mnt/score/constraint/tag_conflict_cost.hpp"

namespace mnt {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("afterIdealEndDateCost", 2)
//         .drop("beforeIdealEndDateCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<CrewConflictCost>();
    assembly.emplace<MinStartDateCost>();
    assembly.emplace<MaxEndDateCost>();
    assembly.emplace<BeforeIdealEndDateCost>();
    assembly.emplace<AfterIdealEndDateCost>();
    assembly.emplace<TagConflictCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace mnt

#endif  // MNT_CONSTRAINTS_HPP
