#ifndef TA_SCORE_CONSTRAINT_MAJOR_PRIORITY_TASK_END_TIME_COST_HPP
#define TA_SCORE_CONSTRAINT_MAJOR_PRIORITY_TASK_END_TIME_COST_HPP

#include "ta/score/constraint/common.hpp"

namespace ta {

// End times of the MAJOR tasks. Per employee: their sum in minutes. Reported on soft2.
struct MajorPriorityTaskEndTimeCost final : PriorityTaskEndTimeCostBase {
    static constexpr double kDefaultWeight = 2.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MajorPriorityTaskEndTimeCost(double weight = kDefaultWeight)
        : PriorityTaskEndTimeCostBase("majorPriorityTaskEndTimeCost", weight, kDefaultLevel,
                                      Priority::MAJOR) {}
};

}  // namespace ta

#endif  // TA_SCORE_CONSTRAINT_MAJOR_PRIORITY_TASK_END_TIME_COST_HPP
