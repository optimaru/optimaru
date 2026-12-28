#ifndef TA_CONSTRAINTS_HPP
#define TA_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include <cstdint>

#include "ta/score/constraint/common.hpp"
#include "ta/score/constraint/critical_priority_task_end_time_cost.hpp"
#include "ta/score/constraint/major_priority_task_end_time_cost.hpp"
#include "ta/score/constraint/minor_priority_task_end_time_cost.hpp"
#include "ta/score/constraint/required_skill_cost.hpp"
#include "ta/score/constraint/squared_makespan_cost.hpp"
#include "ta/score/constraint/unassigned_tasks_cost.hpp"

namespace ta {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly, which lists the global unassignedTasksCost last. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("criticalPriorityTaskEndTimeCost", 2)
//         .drop("majorPriorityTaskEndTimeCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<RequiredSkillCost>();
    assembly.emplace<UnassignedTasksCost>();
    assembly.emplace<SquaredMakespanCost>();
    assembly.emplace<CriticalPriorityTaskEndTimeCost>();
    assembly.emplace<MajorPriorityTaskEndTimeCost>();
    assembly.emplace<MinorPriorityTaskEndTimeCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

// The default weight of a priority's end times (4 / 2 / 1), for the full recompute.
inline std::int64_t priorityWeight(Priority priority) {
    constexpr auto kCritical =
            static_cast<std::int64_t>(CriticalPriorityTaskEndTimeCost::kDefaultWeight);
    constexpr auto kMajor = static_cast<std::int64_t>(MajorPriorityTaskEndTimeCost::kDefaultWeight);
    constexpr auto kMinor = static_cast<std::int64_t>(MinorPriorityTaskEndTimeCost::kDefaultWeight);
    static_assert(kCritical == CriticalPriorityTaskEndTimeCost::kDefaultWeight &&
                          kMajor == MajorPriorityTaskEndTimeCost::kDefaultWeight &&
                          kMinor == MinorPriorityTaskEndTimeCost::kDefaultWeight,
                  "the full recompute assumes integral priority weights");
    switch (priority) {
        case Priority::CRITICAL:
            return kCritical;
        case Priority::MAJOR:
            return kMajor;
        case Priority::MINOR:
        default:
            return kMinor;
    }
}

}  // namespace ta

#endif  // TA_CONSTRAINTS_HPP
