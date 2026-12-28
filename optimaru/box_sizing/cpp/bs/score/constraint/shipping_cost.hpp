#ifndef BS_SCORE_CONSTRAINT_SHIPPING_COST_HPP
#define BS_SCORE_CONSTRAINT_SHIPPING_COST_HPP

#include "bs/score/constraint/common.hpp"

namespace bs {

// What the parcels cost to ship. Per box: the sum over its parcels of quantity * the price of the
// billed weight in the rate table of the parcel's zone. The billed weight is the parcel's weight,
// or the box's dimensional weight (ceil(box volume / dimDivisor)) when that is more. 0 without rate
// tables.
//
// It shares the soft level with the void volume, so the weight is the volume one unit of money is
// worth; 0 by default.
struct ShippingCost final : detail::PerParcelConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit ShippingCost(double weight = kDefaultWeight)
        : PerParcelConstraint("shippingCost", weight, kDefaultLevel) {}
    double term(const BoxSizingProblem& problem, int parcel, int box) const override {
        return static_cast<double>(problem.parcels[parcel].quantity) *
               problem.shippingPrice(parcel, box);
    }
};

}  // namespace bs

#endif  // BS_SCORE_CONSTRAINT_SHIPPING_COST_HPP
