#ifndef TA_SCORE_CONSTRAINT_SQUARED_MAKESPAN_COST_HPP
#define TA_SCORE_CONSTRAINT_SQUARED_MAKESPAN_COST_HPP

#include "ta/score/constraint/common.hpp"

namespace ta {

// The square of an employee's end time, which takes work off the busiest one. Per employee: (end of
// the last task)^2 in minutes^2, 0 without tasks. The default weight kMakespanUnit (10^7) keeps it
// above the priority end times on the same level; it is reported as soft1.
//
// The square is part of the raw cost, so an exponent can still shape it.
struct SquaredMakespanCost final : detail::ChainTermConstraint {
    static constexpr double kDefaultWeight = static_cast<double>(kMakespanUnit);
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit SquaredMakespanCost(double weight = kDefaultWeight)
        : ChainTermConstraint("squaredMakespanCost", weight, kDefaultLevel,
                              detail::TaskChains::kMakespanTerm) {}
};

}  // namespace ta

#endif  // TA_SCORE_CONSTRAINT_SQUARED_MAKESPAN_COST_HPP
