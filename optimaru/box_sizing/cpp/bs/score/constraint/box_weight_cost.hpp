#ifndef BS_SCORE_CONSTRAINT_BOX_WEIGHT_COST_HPP
#define BS_SCORE_CONSTRAINT_BOX_WEIGHT_COST_HPP

#include "bs/score/constraint/common.hpp"

namespace bs {

// Parcel weight above what the box carries. Per box: the sum over its parcels of max(0, weight -
// maxWeight). A parcel is one shipment in its own box, so the weights are not added up against the
// limit.
struct BoxWeightCost final : detail::PerParcelConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit BoxWeightCost(double weight = kDefaultWeight)
        : PerParcelConstraint("boxWeightCost", weight, kDefaultLevel) {}
    double term(const BoxSizingProblem& problem, int parcel, int box) const override {
        return static_cast<double>(problem.weightExcess(parcel, box));
    }
};

}  // namespace bs

#endif  // BS_SCORE_CONSTRAINT_BOX_WEIGHT_COST_HPP
