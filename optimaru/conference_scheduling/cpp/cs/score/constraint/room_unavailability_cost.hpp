#ifndef CS_SCORE_CONSTRAINT_ROOM_UNAVAILABILITY_COST_HPP
#define CS_SCORE_CONSTRAINT_ROOM_UNAVAILABILITY_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// A talk in a room that is closed during its timeslot. Raw cost = slot duration per talk.
struct RoomUnavailabilityCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 100000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RoomUnavailabilityCost(double weight = kDefaultWeight)
        : BreakdownConstraint("roomUnavailabilityCost", weight, kDefaultLevel,
                              &Breakdown::roomUnavailabilityCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_ROOM_UNAVAILABILITY_COST_HPP
