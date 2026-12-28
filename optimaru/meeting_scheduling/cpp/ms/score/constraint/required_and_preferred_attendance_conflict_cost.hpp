#ifndef MS_SCORE_CONSTRAINT_REQUIRED_AND_PREFERRED_ATTENDANCE_CONFLICT_COST_HPP
#define MS_SCORE_CONSTRAINT_REQUIRED_AND_PREFERRED_ATTENDANCE_CONFLICT_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// A person required in one meeting and preferred in another that overlaps it. Raw cost =
// overlapping grains x such attendees, in both directions, summed over the pairs of meetings.
struct RequiredAndPreferredAttendanceConflictCost final : AttendanceTermConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit RequiredAndPreferredAttendanceConflictCost(double weight = kDefaultWeight)
        : AttendanceTermConstraint("requiredAndPreferredAttendanceConflictCost", weight,
                                   kDefaultLevel, AttendanceArcs::RequiredAndPreferred) {}
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_REQUIRED_AND_PREFERRED_ATTENDANCE_CONFLICT_COST_HPP
