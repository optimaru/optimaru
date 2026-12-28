#ifndef TA_SCORE_CONSTRAINT_CRITICAL_PRIORITY_TASK_END_TIME_COST_HPP
#define TA_SCORE_CONSTRAINT_CRITICAL_PRIORITY_TASK_END_TIME_COST_HPP

#include "ta/score/constraint/common.hpp"

namespace ta {

// End times of the CRITICAL tasks. Per employee: their sum in minutes. Reported on soft2.
struct CriticalPriorityTaskEndTimeCost final : PriorityTaskEndTimeCostBase {
    static constexpr double kDefaultWeight = 4.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit CriticalPriorityTaskEndTimeCost(double weight = kDefaultWeight)
        : PriorityTaskEndTimeCostBase("criticalPriorityTaskEndTimeCost", weight, kDefaultLevel,
                                      Priority::CRITICAL) {}
};

}  // namespace ta

#endif  // TA_SCORE_CONSTRAINT_CRITICAL_PRIORITY_TASK_END_TIME_COST_HPP
