#ifndef MS_CONSTRAINTS_ROOM_CONFLICT_COST_HPP
#define MS_CONSTRAINTS_ROOM_CONFLICT_COST_HPP

#include "ms/constraints/common.hpp"

namespace ms {

// Hard, weight 1: roomConflictCost — two meetings in the same room at the
// same time. Raw cost (global) = the grains each pair of meetings sharing a
// room overlap, summed over the pairs; 0 = no room is double-booked.
struct RoomConflictCost final : GrainOccupancyConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RoomConflictCost(double weight = kDefaultWeight)
        : GrainOccupancyConstraint("roomConflictCost", weight, kDefaultLevel) {}

protected:
    std::int64_t total(const GrainOccupancy& grains) const override { return grains.roomPairs(); }
};

}  // namespace ms

#endif  // MS_CONSTRAINTS_ROOM_CONFLICT_COST_HPP
