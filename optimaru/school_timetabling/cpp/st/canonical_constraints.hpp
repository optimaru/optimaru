#ifndef ST_CANONICAL_CONSTRAINTS_HPP
#define ST_CANONICAL_CONSTRAINTS_HPP

// All constraint components, one file each under score/constraint/: slot/ (costs of one slot),
// teacher/ and class_gap_cost.hpp (the days and weeks of teachers and classes, read from
// occupancy.hpp) and global/ (costs over several slots). To add one: a file, an include here and,
// for the default set, a line in buildDefaultSet() below.

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "st/score/constraint/class_gap_cost.hpp"
#include "st/score/constraint/common.hpp"
#include "st/score/constraint/global/block_adjacency_cost.hpp"
#include "st/score/constraint/global/course_max_periods_per_day_cost.hpp"
#include "st/score/constraint/global/fixed_slots_cost.hpp"
#include "st/score/constraint/global/global_constraint.hpp"
#include "st/score/constraint/global/parallel_groups_cost.hpp"
#include "st/score/constraint/global/unassigned_lessons_cost.hpp"
#include "st/score/constraint/occupancy.hpp"
#include "st/score/constraint/slot/avoided_period_cost.hpp"
#include "st/score/constraint/slot/class_conflict_cost.hpp"
#include "st/score/constraint/slot/disallowed_slot_cost.hpp"
#include "st/score/constraint/slot/non_preferred_period_cost.hpp"
#include "st/score/constraint/slot/room_capacity_cost.hpp"
#include "st/score/constraint/slot/teacher_conflict_cost.hpp"
#include "st/score/constraint/teacher/teacher_free_day_cost.hpp"
#include "st/score/constraint/teacher/teacher_gap_cost.hpp"
#include "st/score/constraint/teacher/teacher_max_consecutive_periods_cost.hpp"
#include "st/score/constraint/teacher/teacher_max_periods_cost.hpp"
#include "st/score/constraint/teacher/teacher_workday_cost.hpp"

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
namespace detail {

struct DefaultSet {
    ConstraintAssembly assembly;
    std::vector<std::string> order;  // registry names, in emplace order
};

// The names are recorded in catalog order, because ConstraintAssembly lists its unit constraints
// before its globals.
inline DefaultSet buildDefaultSet() {
    DefaultSet set;
    auto add = [&set](auto component) {
        set.order.push_back(component->name);
        set.assembly.add(std::move(component));
    };
    add(std::make_unique<UnassignedLessonsCost>());
    add(std::make_unique<ClassConflictCost>());
    add(std::make_unique<TeacherConflictCost>());
    add(std::make_unique<DisallowedSlotCost>());
    add(std::make_unique<RoomCapacityCost>());
    add(std::make_unique<CourseMaxPeriodsPerDayCost>());
    add(std::make_unique<BlockAdjacencyCost>());
    add(std::make_unique<TeacherMaxPeriodsCost>());
    add(std::make_unique<TeacherMaxConsecutivePeriodsCost>());
    add(std::make_unique<TeacherGapCost>());
    add(std::make_unique<TeacherWorkdayCost>());
    add(std::make_unique<TeacherFreeDayCost>());
    add(std::make_unique<ClassGapCost>());
    add(std::make_unique<AvoidedPeriodCost>());
    add(std::make_unique<NonPreferredPeriodCost>());
    add(std::make_unique<FixedSlotsCost>());
    add(std::make_unique<ParallelGroupsCost>());
    return set;
}

}  // namespace detail

inline ConstraintAssembly defaultConstraints() {
    return std::move(detail::buildDefaultSet().assembly);
}

// The names of the default set, in catalog order.
inline std::vector<std::string> constraintOrder() { return detail::buildDefaultSet().order; }

// The default constraints, put straight into a calculator.
inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace st::canon

#endif  // ST_CANONICAL_CONSTRAINTS_HPP
