#ifndef MS_SCORE_CONSTRAINT_REQUIRED_AND_PREFERRED_ATTENDANCE_CONFLICT_COST_HPP
#define MS_SCORE_CONSTRAINT_REQUIRED_AND_PREFERRED_ATTENDANCE_CONFLICT_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// Medium, weight 1 (medium units): requiredAndPreferredAttendanceConflictCost
// — a person required at one meeting and merely preferred at another that
// overlaps it. Raw cost (global) = overlapping grains x such (required,
// preferred) attendee pairs, summed over meeting pairs in both directions
// (person-grains) — which is why the arc carries a forward and a reverse
// weight and this component sums them; 0 = no such clash.
//
// The domain folds the medium level into the engine's soft level as
// `medium * kMediumScale` (kMediumFold in domain.hpp); the fold lives in the
// calculator, not in this weight. hard() gives 1 hard per person-grain,
// soft() 1 soft per person-grain.
struct RequiredAndPreferredAttendanceConflictCost final : AttendanceTermConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit RequiredAndPreferredAttendanceConflictCost(double weight = kDefaultWeight)
        : AttendanceTermConstraint("requiredAndPreferredAttendanceConflictCost", weight,
                                   kDefaultLevel, AttendanceArcs::RequiredAndPreferred) {}
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_REQUIRED_AND_PREFERRED_ATTENDANCE_CONFLICT_COST_HPP
