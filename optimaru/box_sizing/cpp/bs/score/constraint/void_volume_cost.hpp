#ifndef BS_SCORE_CONSTRAINT_VOID_VOLUME_COST_HPP
#define BS_SCORE_CONSTRAINT_VOID_VOLUME_COST_HPP

#include "bs/score/constraint/common.hpp"

namespace bs {

// The air shipped, the objective. Per box: the sum over its parcels of quantity * (box volume -
// parcel volume). A parcel larger than its box counts 0, so the cost is never negative.
struct VoidVolumeCost final : detail::PerParcelConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit VoidVolumeCost(double weight = kDefaultWeight)
        : PerParcelConstraint("voidVolumeCost", weight, kDefaultLevel) {}
    double term(const BoxSizingProblem& problem, int parcel, int box) const override {
        return static_cast<double>(problem.voidOf(parcel, box));
    }
};

}  // namespace bs

#endif  // BS_SCORE_CONSTRAINT_VOID_VOLUME_COST_HPP
