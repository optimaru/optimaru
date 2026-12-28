#ifndef MS_SCORE_CONSTRAINT_ROOM_CONFLICT_COST_HPP
#define MS_SCORE_CONSTRAINT_ROOM_CONFLICT_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// Two meetings in one room at the same time. Raw cost = the overlapping grains of every pair in one
// room, summed.
struct RoomConflictCost final : GrainOccupancyConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RoomConflictCost(double weight = kDefaultWeight)
        : GrainOccupancyConstraint("roomConflictCost", weight, kDefaultLevel) {}

protected:
    const std::int64_t& total(const GrainOccupancy& grains) const override {
        return grains.roomPairs();
    }
    std::int64_t total(const GrainOccupancy::Totals& totals) const override {
        return totals.roomPairs;
    }
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_ROOM_CONFLICT_COST_HPP
