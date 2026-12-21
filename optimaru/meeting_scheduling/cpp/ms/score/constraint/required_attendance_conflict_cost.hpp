#ifndef MS_SCORE_CONSTRAINT_REQUIRED_ATTENDANCE_CONFLICT_COST_HPP
#define MS_SCORE_CONSTRAINT_REQUIRED_ATTENDANCE_CONFLICT_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// Hard, weight 1: requiredAttendanceConflictCost — a person REQUIRED at two
// meetings that overlap. Somebody who must attend two meetings at once makes
// the schedule impossible, hence hard. Raw cost (global) = overlapping grains
// x shared required attendees, summed over meeting pairs (person-grains);
// 0 = nobody required anywhere is double-booked.
//
// The same-meeting term (a meeting listing one person as required twice) is
// folded in here rather than split off, so this component is exactly
// one rule.
struct RequiredAttendanceConflictCost final : AttendanceTermConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RequiredAttendanceConflictCost(double weight = kDefaultWeight)
        : AttendanceTermConstraint("requiredAttendanceConflictCost", weight, kDefaultLevel,
                                   AttendanceArcs::Required) {}
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_REQUIRED_ATTENDANCE_CONFLICT_COST_HPP
