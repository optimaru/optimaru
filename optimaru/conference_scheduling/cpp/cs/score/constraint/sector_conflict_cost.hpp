#ifndef CS_SCORE_CONSTRAINT_SECTOR_CONFLICT_COST_HPP
#define CS_SCORE_CONSTRAINT_SECTOR_CONFLICT_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Two overlapping talks for the same sector. Raw cost = shared sectors x overlap minutes per pair.
struct SectorConflictCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit SectorConflictCost(double weight = kDefaultWeight)
        : BreakdownConstraint("sectorConflictCost", weight, kDefaultLevel,
                              &Breakdown::sectorConflictCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_SECTOR_CONFLICT_COST_HPP
