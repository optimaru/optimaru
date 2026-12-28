#ifndef TA_SCORE_CONSTRAINT_MINOR_PRIORITY_TASK_END_TIME_COST_HPP
#define TA_SCORE_CONSTRAINT_MINOR_PRIORITY_TASK_END_TIME_COST_HPP

#include "ta/score/constraint/common.hpp"

namespace ta {

// End times of the MINOR tasks. Per employee: their sum in minutes. Reported on soft2.
struct MinorPriorityTaskEndTimeCost final : PriorityTaskEndTimeCostBase {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MinorPriorityTaskEndTimeCost(double weight = kDefaultWeight)
        : PriorityTaskEndTimeCostBase("minorPriorityTaskEndTimeCost", weight, kDefaultLevel,
                                      Priority::MINOR) {}
};

}  // namespace ta

#endif  // TA_SCORE_CONSTRAINT_MINOR_PRIORITY_TASK_END_TIME_COST_HPP
