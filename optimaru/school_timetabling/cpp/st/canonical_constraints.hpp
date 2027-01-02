#ifndef ST_CANONICAL_CONSTRAINTS_HPP
#define ST_CANONICAL_CONSTRAINTS_HPP

// The default constraints: one component per *_cost.hpp below score/constraint/, in the order of
// the file names. slot/ has the costs of one slot, teacher/ and class_gap_cost.hpp those of the
// days and weeks of teachers and classes (read from occupancy.hpp), global/ those over several
// slots. To add one, add a file: scripts/catalog.py writes the list at every build. What the
// components share is in common.hpp.

#include <utility>

#include "st/catalog/constraints.hpp"
#include "st/score/calculation/objective_weights.hpp"
#include "st/score/constraint/common.hpp"

namespace st::canon {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("teacherGapCost", 40)
//         .drop("teacherWorkdayCost")
//         .soft("unassignedLessonsCost")   // partial timetabling
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    return optimaru::default_assembly_of<ConstraintAssembly, CatalogConstraints>();
}

// The default constraints with the soft weights of a Solver::Config. One without a field in
// ObjectiveWeights keeps its default weight.
inline ConstraintAssembly defaultConstraints(const ObjectiveWeights& weights) {
    return std::move(defaultConstraints()
                             .weight("teacherGapCost", weights.teacherGapCost)
                             .weight("teacherWorkdayCost", weights.teacherWorkdayCost)
                             .weight("teacherFreeDayCost", weights.teacherFreeDayCost)
                             .weight("classGapCost", weights.classGapCost)
                             .weight("avoidedPeriodCost", weights.avoidedPeriodCost)
                             .weight("nonPreferredPeriodCost", weights.nonPreferredPeriodCost));
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace st::canon

#endif  // ST_CANONICAL_CONSTRAINTS_HPP
