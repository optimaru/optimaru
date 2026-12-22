#ifndef PJS_SCORE_CONSTRAINT_MAKESPAN_COST_HPP
#define PJS_SCORE_CONSTRAINT_MAKESPAN_COST_HPP

#include "pjs/score/constraint/common.hpp"

namespace pjs {

// Soft, weight 1: makespanCost — the latest SINK end date, i.e. when the
// last project finishes. Raw cost (one global value, a max rather than a
// total) = max over SINK allocations of endDate, a day index counted from
// day 0 (release dates do not move it), so 0 = every project ends on day 0
// (or there is no SINK at all). One penalty for the whole schedule, not one
// per project, so shortening any project other than the last one is free on
// this term. The exponent shapes that value.
struct MakespanCost final : ScheduleDatesConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MakespanCost(double weight = kDefaultWeight)
        : ContextGlobalConstraint("makespanCost", weight, kDefaultLevel) {}
    double cost() const override { return static_cast<double>(context().makespan()); }
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_MAKESPAN_COST_HPP
