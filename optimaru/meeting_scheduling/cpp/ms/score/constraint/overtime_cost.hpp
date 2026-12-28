#ifndef MS_SCORE_CONSTRAINT_OVERTIME_COST_HPP
#define MS_SCORE_CONSTRAINT_OVERTIME_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// A meeting that runs past the end of the calendar: no TimeGrain exists at its last grain index.
// Raw cost per meeting = that index, not the overrun, so running further over costs more.
struct OvertimeCost final : PerAssignmentConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit OvertimeCost(double weight = kDefaultWeight)
        : PerAssignmentConstraint("overtimeCost", weight, kDefaultLevel) {}
    double assignmentCost(const MeetingSchedule& schedule, int unit,
                          int assignmentIndex) const override {
        int start = 0;
        int end = 0;
        detail::spanOf(schedule, unit, assignmentIndex, start, end);
        const int lastIndex = end - 1;
        if (schedule.grainCountAtOffset(lastIndex - schedule.grainIndexBase) != 0) return 0.0;
        return static_cast<double>(lastIndex);
    }
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_OVERTIME_COST_HPP
