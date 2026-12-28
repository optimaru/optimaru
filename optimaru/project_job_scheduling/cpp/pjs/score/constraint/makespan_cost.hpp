#ifndef PJS_SCORE_CONSTRAINT_MAKESPAN_COST_HPP
#define PJS_SCORE_CONSTRAINT_MAKESPAN_COST_HPP

#include "pjs/score/constraint/common.hpp"

namespace pjs {

// The latest SINK end date: the day the last project ends, counted from day 0 and not from the
// release dates. One value for the whole schedule (a max), which the exponent shapes.
struct MakespanCost final : ScheduleDatesConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MakespanCost(double weight = kDefaultWeight)
        : ContextGlobalConstraint("makespanCost", weight, kDefaultLevel) {}
    double cost() const override { return static_cast<double>(context().makespan()); }
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_MAKESPAN_COST_HPP
