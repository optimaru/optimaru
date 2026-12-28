#ifndef MS_SCORE_CONSTRAINT_MEETING_END_TIME_COST_HPP
#define MS_SCORE_CONSTRAINT_MEETING_END_TIME_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// Moves the schedule to the front of the calendar. Raw cost per meeting = its last grain index.
struct MeetingEndTimeCost final : PerAssignmentConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MeetingEndTimeCost(double weight = kDefaultWeight)
        : PerAssignmentConstraint("meetingEndTimeCost", weight, kDefaultLevel) {}
    double assignmentCost(const MeetingSchedule& schedule, int unit,
                          int assignmentIndex) const override {
        int start = 0;
        int end = 0;
        detail::spanOf(schedule, unit, assignmentIndex, start, end);
        return static_cast<double>(end - 1);
    }
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_MEETING_END_TIME_COST_HPP
