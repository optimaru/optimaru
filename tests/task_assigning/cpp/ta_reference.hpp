// The default score counted from nothing, without the components. A constraint that is on by
// default has its term here too.
#ifndef TA_TEST_REFERENCE_HPP
#define TA_TEST_REFERENCE_HPP

#include <cstdint>

#include "ta/constraints.hpp"
#include "ta/model/domain.hpp"
#include "ta/score/calculation/score_calculator.hpp"

namespace ta::reference {

// The reference counts one per raw unit on hard, medium and soft1, so the components' default
// weights have to be these.
static_assert(RequiredSkillCost::kDefaultWeight == 1.0 &&
                      UnassignedTasksCost::kDefaultWeight == 1.0 &&
                      SquaredMakespanCost::kDefaultWeight == static_cast<double>(kMakespanUnit),
              "the reference assumes the component defaults");
static_assert(RequiredSkillCost::kDefaultLevel == optimaru::Level::Hard &&
                      UnassignedTasksCost::kDefaultLevel == optimaru::Level::Medium &&
                      SquaredMakespanCost::kDefaultLevel == optimaru::Level::Soft,
              "the reference assumes the component levels");

// The default weight of a priority's end times (4 / 2 / 1).
inline std::int64_t priorityWeight(Priority priority) {
    constexpr auto kCritical =
            static_cast<std::int64_t>(CriticalPriorityTaskEndTimeCost::kDefaultWeight);
    constexpr auto kMajor = static_cast<std::int64_t>(MajorPriorityTaskEndTimeCost::kDefaultWeight);
    constexpr auto kMinor = static_cast<std::int64_t>(MinorPriorityTaskEndTimeCost::kDefaultWeight);
    static_assert(kCritical == CriticalPriorityTaskEndTimeCost::kDefaultWeight &&
                          kMajor == MajorPriorityTaskEndTimeCost::kDefaultWeight &&
                          kMinor == MinorPriorityTaskEndTimeCost::kDefaultWeight,
                  "the reference assumes integral priority weights");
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

inline Score score(TaskAssigningSolution& solution) {
    ScoreCalculator::updateShadowVariables(solution);

    std::int64_t missingSkillTotal = 0;     // hard[0]  requiredSkillCost
    std::int64_t unassignedTotal = 0;       // soft[0]  unassignedTasksCost
    std::int64_t makespanSquaredTotal = 0;  // soft[1]  squaredMakespanCost
    std::int64_t weightedEndTimeTotal = 0;  // soft[2]  *PriorityTaskEndTimeCost

    for (const Employee& employee : solution.employees) {
        Minutes employeeEndTime = 0;  // 0 when empty
        for (int taskIndex : employee.tasks) {
            const Task& task = solution.tasks[taskIndex];
            const Minutes endTime = task.startTime + solution.taskDuration(task, task.employee);
            missingSkillTotal += solution.missingSkillCount(task, task.employee);
            weightedEndTimeTotal += priorityWeight(task.priority) * endTime;
            employeeEndTime = endTime;  // the LAST task's end time
        }
        // 0 for an employee without tasks.
        makespanSquaredTotal += employeeEndTime * employeeEndTime;
    }
    for (const Task& task : solution.tasks) {
        if (task.employee < 0) ++unassignedTotal;
    }

    return {-missingSkillTotal, -unassignedTotal, -makespanSquaredTotal, -weightedEndTimeTotal};
}

}  // namespace ta::reference

#endif  // TA_TEST_REFERENCE_HPP
