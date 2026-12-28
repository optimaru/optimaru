#ifndef MS_SCORE_CONSTRAINT_DAY_CROSSING_COST_HPP
#define MS_SCORE_CONSTRAINT_DAY_CROSSING_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// A meeting that ends on another day than it starts. Raw cost per meeting = the TimeGrains at its
// last grain index on another day (normally 0 or 1). A meeting past the end of the calendar costs 0
// here; see overtimeCost.
struct DayCrossingCost final : PerAssignmentConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit DayCrossingCost(double weight = kDefaultWeight)
        : PerAssignmentConstraint("dayCrossingCost", weight, kDefaultLevel) {}
    double assignmentCost(const MeetingSchedule& schedule, int unit,
                          int assignmentIndex) const override {
        int start = 0;
        int end = 0;
        detail::spanOf(schedule, unit, assignmentIndex, start, end);
        const int lastOffset = end - 1 - schedule.grainIndexBase;
        const int startDay = schedule.timeGrains[schedule.timeGrainPosOf(unit)].dayOfYear;
        return static_cast<double>(schedule.grainCountAtOffset(lastOffset) -
                                   schedule.grainCountAtOffsetOnDay(lastOffset, startDay));
    }
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_DAY_CROSSING_COST_HPP
