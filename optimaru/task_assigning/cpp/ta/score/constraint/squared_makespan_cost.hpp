#ifndef TA_SCORE_CONSTRAINT_SQUARED_MAKESPAN_COST_HPP
#define TA_SCORE_CONSTRAINT_SQUARED_MAKESPAN_COST_HPP

#include "ta/score/constraint/common.hpp"

namespace ta {

// Soft, weight kMakespanUnit (10^7): squaredMakespanCost — every employee
// penalizes the SQUARE of its end time, which is what pushes work off the
// busiest employee instead of merely shortening the total. Raw cost per
// employee = (end time of the last task)^2 in minutes^2, so 0 = an employee
// without tasks (it ends at 0). The soft[1] level: the default
// weight 10^7 carries it above the priority end times (soft[2]) on the one
// soft level, the packing the Score adapter decodes (domain.hpp).
//
// The squaring lives in the raw cost rather than in `exponent` on purpose: the
// exponent shapes each unit's raw cost before the weight; here the square is
// the constraint's own definition, so a caller can still shape it further.
struct SquaredMakespanCost final : detail::ChainTermConstraint {
    static constexpr double kDefaultWeight = static_cast<double>(kMakespanUnit);
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit SquaredMakespanCost(double weight = kDefaultWeight)
        : ChainTermConstraint("squaredMakespanCost", weight, kDefaultLevel,
                              detail::TaskChains::kMakespanTerm) {}
};

}  // namespace ta

#endif  // TA_SCORE_CONSTRAINT_SQUARED_MAKESPAN_COST_HPP
