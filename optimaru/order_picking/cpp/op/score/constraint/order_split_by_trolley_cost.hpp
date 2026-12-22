#ifndef OP_SCORE_CONSTRAINT_ORDER_SPLIT_BY_TROLLEY_COST_HPP
#define OP_SCORE_CONSTRAINT_ORDER_SPLIT_BY_TROLLEY_COST_HPP

#include "op/score/constraint/common.hpp"

namespace op {

// Soft, weight 1'000: orderSplitByTrolleyCost — one point per (order,
// trolley) pairing, so an order carried by three trolleys costs three times as
// much as one carried by a single trolley. Expensive against the distance
// terms on purpose: an order arriving in pieces is a packing problem
// downstream.
//
// Raw cost per trolley = the number of distinct orders with a pick on it.
// NOT "0 = no split": an order carried
// whole by one trolley still costs 1, so the total is never below the number
// of orders that have assigned picks; only an empty trolley costs 0.
//
// Counted per trolley here (distinct orders on this trolley) rather than per
// order (distinct trolleys of this order); both sum to the same number of
// (order, trolley) pairs, and the per-trolley form is the one that decomposes.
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
