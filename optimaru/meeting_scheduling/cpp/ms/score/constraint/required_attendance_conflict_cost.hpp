#ifndef MS_SCORE_CONSTRAINT_REQUIRED_ATTENDANCE_CONFLICT_COST_HPP
#define MS_SCORE_CONSTRAINT_REQUIRED_ATTENDANCE_CONFLICT_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// A person required in two overlapping meetings. Raw cost = overlapping grains x shared required
// attendees, summed over the pairs of meetings. A meeting that lists a person as required twice
// conflicts with itself.
struct RequiredAttendanceConflictCost final : AttendanceTermConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RequiredAttendanceConflictCost(double weight = kDefaultWeight)
        : AttendanceTermConstraint("requiredAttendanceConflictCost", weight, kDefaultLevel,
                                   AttendanceArcs::Required) {}
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_REQUIRED_ATTENDANCE_CONFLICT_COST_HPP
