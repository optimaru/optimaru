#ifndef MS_SCORE_CONSTRAINT_PREFERRED_ATTENDANCE_CONFLICT_COST_HPP
#define MS_SCORE_CONSTRAINT_PREFERRED_ATTENDANCE_CONFLICT_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// Medium, weight 1 (medium units): preferredAttendanceConflictCost — a
// person who would PREFER to attend two meetings that overlap. Not
// impossible, just a shame, which is why it sits on the medium level below
// the hard rules and above every soft comfort term. Raw cost (global) =
// overlapping grains x shared preferred attendees, summed over meeting pairs
// (person-grains); 0 = no such clash.
//
// Folded into the engine's soft level as `medium * kMediumScale` by the
// calculator (kMediumFold in domain.hpp), not by this weight.
struct PreferredAttendanceConflictCost final : AttendanceTermConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit PreferredAttendanceConflictCost(double weight = kDefaultWeight)
        : AttendanceTermConstraint("preferredAttendanceConflictCost", weight, kDefaultLevel,
                                   AttendanceArcs::Preferred) {}
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_PREFERRED_ATTENDANCE_CONFLICT_COST_HPP
