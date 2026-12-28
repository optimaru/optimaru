#ifndef BS_SCORE_CONSTRAINT_BOX_TYPE_COST_HPP
#define BS_SCORE_CONSTRAINT_BOX_TYPE_COST_HPP

#include "bs/score/constraint/common.hpp"

namespace bs {

// The number of distinct boxes in use: those a parcel ships in and the required ones. The weight is
// the fixed cost of stocking one more size, in the units of the soft level; 0 by default. A global,
// so that the exponent shapes the count and a required box counts without a parcel.
struct BoxTypeCost final : detail::BoxTypeCount {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit BoxTypeCost(double weight = kDefaultWeight)
        : BoxTypeCount("boxTypeCost", weight, kDefaultLevel) {}
    double cost() const override { return static_cast<double>(count_); }
};

}  // namespace bs

#endif  // BS_SCORE_CONSTRAINT_BOX_TYPE_COST_HPP
