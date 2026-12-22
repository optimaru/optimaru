#ifndef OP_SCORE_CONSTRAINT_TROLLEY_CAPACITY_COST_HPP
#define OP_SCORE_CONSTRAINT_TROLLEY_CAPACITY_COST_HPP

#include <algorithm>
#include <cstdint>

#include "op/score/constraint/common.hpp"

namespace op {

// Hard, weight 1: trolleyCapacityCost — how many buckets a trolley is short
// of. Raw cost per
// trolley = max(0, required buckets - bucketCount), so 0 = the trolley carries
// enough buckets. Each ORDER on the trolley rounds its own volume up to a
// whole number of buckets, because buckets are never shared between orders;
// that rounding is exactly what makes splitting an order across trolleys
// waste capacity.
struct TrolleyCapacityCost final : detail::TrolleyLoadsConstraint<TrolleyCapacityCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TrolleyCapacityCost(double weight = kDefaultWeight)
        : detail::TrolleyLoadsConstraint<TrolleyCapacityCost>("trolleyCapacityCost", weight,
                                                              kDefaultLevel) {}
    static std::int64_t of(const Trolley& trolley, const detail::TrolleyLoads::Totals& totals) {
        return std::max<std::int64_t>(0, totals.buckets - trolley.bucketCount);
    }
};

}  // namespace op

#endif  // OP_SCORE_CONSTRAINT_TROLLEY_CAPACITY_COST_HPP
