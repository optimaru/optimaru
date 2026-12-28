#ifndef OP_SCORE_CONSTRAINT_TROLLEY_CAPACITY_COST_HPP
#define OP_SCORE_CONSTRAINT_TROLLEY_CAPACITY_COST_HPP

#include <algorithm>
#include <cstdint>

#include "op/score/constraint/common.hpp"

namespace op {

// Buckets a trolley is short of. Per trolley: max(0, required buckets - bucketCount). Each order on
// the trolley rounds its own volume up to whole buckets, since orders do not share them.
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
