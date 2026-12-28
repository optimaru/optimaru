#ifndef MS_SCORE_CONSTRAINT_PREFERRED_ATTENDANCE_CONFLICT_COST_HPP
#define MS_SCORE_CONSTRAINT_PREFERRED_ATTENDANCE_CONFLICT_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// A person preferred in two overlapping meetings. Raw cost = overlapping grains x shared preferred
// attendees, summed over the pairs of meetings.
struct PreferredAttendanceConflictCost final : AttendanceTermConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit PreferredAttendanceConflictCost(double weight = kDefaultWeight)
        : AttendanceTermConstraint("preferredAttendanceConflictCost", weight, kDefaultLevel,
                                   AttendanceArcs::Preferred) {}
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_PREFERRED_ATTENDANCE_CONFLICT_COST_HPP
