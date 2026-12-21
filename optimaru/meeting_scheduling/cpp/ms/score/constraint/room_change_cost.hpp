#ifndef MS_SCORE_CONSTRAINT_ROOM_CHANGE_COST_HPP
#define MS_SCORE_CONSTRAINT_ROOM_CHANGE_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// Soft, weight 1: roomChangeCost — a shared attendee whose next meeting
// starts within two grains but in a different room, so they have to pack up
// and walk. Unlike the three conflict constraints this one is not about overlap: it
// fires precisely when the meetings do NOT overlap much. Raw cost (global) =
// for every such pair of meetings, the shared-attendance multiplicity
// (attendee room switches); 0 = nobody changes rooms between close meetings.
//
// "Next" orders TimeGrains by (day, then starting minute) and
// must be strict — two meetings starting at the same grain have no earlier
// one, so nobody walks between them.
struct RoomChangeCost final : AttendanceTermConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit RoomChangeCost(double weight = kDefaultWeight)
        : AttendanceTermConstraint("roomChangeCost", weight, kDefaultLevel,
                                   AttendanceArcs::RoomChange) {}
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_ROOM_CHANGE_COST_HPP
