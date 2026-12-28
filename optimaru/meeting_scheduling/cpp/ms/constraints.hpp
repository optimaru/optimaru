#ifndef MS_CONSTRAINTS_HPP
#define MS_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "ms/score/constraint/common.hpp"
#include "ms/score/constraint/consecutive_meetings_cost.hpp"
#include "ms/score/constraint/day_crossing_cost.hpp"
#include "ms/score/constraint/larger_room_capacity_cost.hpp"
#include "ms/score/constraint/meeting_end_time_cost.hpp"
#include "ms/score/constraint/meeting_overlap_cost.hpp"
#include "ms/score/constraint/overtime_cost.hpp"
#include "ms/score/constraint/preferred_attendance_conflict_cost.hpp"
#include "ms/score/constraint/required_and_preferred_attendance_conflict_cost.hpp"
#include "ms/score/constraint/required_attendance_conflict_cost.hpp"
#include "ms/score/constraint/room_capacity_cost.hpp"
#include "ms/score/constraint/room_change_cost.hpp"
#include "ms/score/constraint/room_conflict_cost.hpp"

namespace ms {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("largerRoomCapacityCost", 2)
//         .drop("overtimeCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<RoomConflictCost>();
    assembly.emplace<OvertimeCost>();
    assembly.emplace<RequiredAttendanceConflictCost>();
    assembly.emplace<RoomCapacityCost>();
    assembly.emplace<DayCrossingCost>();
    assembly.emplace<RequiredAndPreferredAttendanceConflictCost>();
    assembly.emplace<PreferredAttendanceConflictCost>();
    assembly.emplace<MeetingEndTimeCost>();
    assembly.emplace<ConsecutiveMeetingsCost>();
    assembly.emplace<MeetingOverlapCost>();
    assembly.emplace<LargerRoomCapacityCost>();
    assembly.emplace<RoomChangeCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace ms

#endif  // MS_CONSTRAINTS_HPP
