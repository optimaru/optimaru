#ifndef OP_SCORE_CONSTRAINT_ORDER_SPLIT_BY_TROLLEY_COST_HPP
#define OP_SCORE_CONSTRAINT_ORDER_SPLIT_BY_TROLLEY_COST_HPP

#include "op/score/constraint/common.hpp"

namespace op {

// Orders split over trolleys: the number of (order, trolley) pairs. Per trolley: the distinct
// orders with a pick on it, which sums to the same as the trolleys per order. An order on one
// trolley still counts 1, so the total is 0 only without assigned picks. The default weight is high
// against the meters walked.
struct OrderSplitByTrolleyCost final : detail::TrolleyLoadsConstraint<OrderSplitByTrolleyCost> {
    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit OrderSplitByTrolleyCost(double weight = kDefaultWeight)
        : detail::TrolleyLoadsConstraint<OrderSplitByTrolleyCost>("orderSplitByTrolleyCost", weight,
                                                                  kDefaultLevel) {}
    static std::int64_t of(const Trolley& /*trolley*/, const detail::TrolleyLoads::Totals& totals) {
        return totals.orders;
    }
};

}  // namespace op

#endif  // OP_SCORE_CONSTRAINT_ORDER_SPLIT_BY_TROLLEY_COST_HPP
