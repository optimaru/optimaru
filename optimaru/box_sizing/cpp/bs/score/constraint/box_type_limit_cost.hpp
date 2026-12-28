#ifndef BS_SCORE_CONSTRAINT_BOX_TYPE_LIMIT_COST_HPP
#define BS_SCORE_CONSTRAINT_BOX_TYPE_LIMIT_COST_HPP

#include "bs/score/constraint/common.hpp"

namespace bs {

// Distinct boxes in use (the required ones included) above maxBoxTypes; one total, 0 without a
// limit. Moving one parcel rarely takes a box out of use, hence the solver's CloseBoxMove,
// OpenBoxMove and SwapBoxMove.
struct BoxTypeLimitCost final : detail::BoxTypeCount {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit BoxTypeLimitCost(double weight = kDefaultWeight)
        : BoxTypeCount("boxTypeLimitCost", weight, kDefaultLevel) {}
    double cost() const override {
        return limit_ >= 0 && count_ > limit_ ? static_cast<double>(count_ - limit_) : 0.0;
    }
};

}  // namespace bs

#endif  // BS_SCORE_CONSTRAINT_BOX_TYPE_LIMIT_COST_HPP
