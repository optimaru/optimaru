#ifndef MS_SCORE_CONSTRAINT_ROOM_CHANGE_COST_HPP
#define MS_SCORE_CONSTRAINT_ROOM_CHANGE_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// Attendees who change rooms between close meetings: the later one starts at most two grains after
// the earlier one ends, or while it still runs. Raw cost = the shared attendees of such pairs in
// different rooms. Meetings that start at the same grain cost nothing.
struct RoomChangeCost final : AttendanceTermConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit RoomChangeCost(double weight = kDefaultWeight)
        : AttendanceTermConstraint("roomChangeCost", weight, kDefaultLevel,
                                   AttendanceArcs::RoomChange) {}
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_ROOM_CHANGE_COST_HPP
