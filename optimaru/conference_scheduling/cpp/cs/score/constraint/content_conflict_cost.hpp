#ifndef CS_SCORE_CONSTRAINT_CONTENT_CONFLICT_COST_HPP
#define CS_SCORE_CONSTRAINT_CONTENT_CONFLICT_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Two overlapping talks of the same content. Raw cost = shared content tags x overlap minutes per
// pair.
struct ContentConflictCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 100.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit ContentConflictCost(double weight = kDefaultWeight)
        : BreakdownConstraint("contentConflictCost", weight, kDefaultLevel,
                              &Breakdown::contentConflictCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_CONTENT_CONFLICT_COST_HPP
