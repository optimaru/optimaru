#ifndef BS_SCORE_CONSTRAINT_PARCEL_FIT_COST_HPP
#define BS_SCORE_CONSTRAINT_PARCEL_FIT_COST_HPP

#include "bs/score/constraint/common.hpp"

namespace bs {

// Parcels that do not fit their box in any rotation. Per box: the length by which its parcels
// exceed it, summed over the three sorted sides. The quantity does not multiply it.
struct ParcelFitCost final : detail::PerParcelConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ParcelFitCost(double weight = kDefaultWeight)
        : PerParcelConstraint("parcelFitCost", weight, kDefaultLevel) {}
    double term(const BoxSizingProblem& problem, int parcel, int box) const override {
        return static_cast<double>(problem.fitExcess(parcel, box));
    }
};

}  // namespace bs

#endif  // BS_SCORE_CONSTRAINT_PARCEL_FIT_COST_HPP
