#ifndef CS_SCORE_CONSTRAINT_POPULAR_TALKS_ROOM_SIZE_COST_HPP
#define CS_SCORE_CONSTRAINT_POPULAR_TALKS_ROOM_SIZE_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// A talk with fewer favorites in a larger room than a talk with more. Raw cost = both durations per
// pair.
struct PopularTalksRoomSizeCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit PopularTalksRoomSizeCost(double weight = kDefaultWeight)
        : BreakdownConstraint("popularTalksRoomSizeCost", weight, kDefaultLevel,
                              &Breakdown::popularTalksRoomSizeCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_POPULAR_TALKS_ROOM_SIZE_COST_HPP
