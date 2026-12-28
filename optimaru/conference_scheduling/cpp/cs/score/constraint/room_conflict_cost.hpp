#ifndef CS_SCORE_CONSTRAINT_ROOM_CONFLICT_COST_HPP
#define CS_SCORE_CONSTRAINT_ROOM_CONFLICT_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Two talks in one room at overlapping times. Raw cost = overlap minutes per pair.
struct RoomConflictCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RoomConflictCost(double weight = kDefaultWeight)
        : BreakdownConstraint("roomConflictCost", weight, kDefaultLevel,
                              &Breakdown::roomConflictCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_ROOM_CONFLICT_COST_HPP
