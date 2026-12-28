#ifndef PDP_SCORE_CONSTRAINT_SQUARED_ORDER_AGE_COST_HPP
#define PDP_SCORE_CONSTRAINT_SQUARED_ORDER_AGE_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// How long each order waits, squared so that one very late order costs more than several slightly
// late ones. Per vehicle: the sum over its dropoffs of (finish - Delivery::orderTime)^2 in seconds
// squared, with finish = max(arrival, minStartTime) + service. The square is part of the raw cost,
// so exponent 2 gives a 4th power.
//
// The unassigned list charges each of its dropoffs as if it finished kUnassignedFinish into the
// plan; otherwise leaving out the oldest orders would be cheapest.
struct SquaredOrderAgeCost final : PdpUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr Seconds kUnassignedFinish = 3600;

    explicit SquaredOrderAgeCost(double weight = kDefaultWeight)
        : PdpUnitConstraint("squaredOrderAgeCost", weight, kDefaultLevel) {}

    double cost(const PdpRoutePlan& p, int u, const std::vector<int>& m) const override {
        double total = 0;
        const auto charge = [&](const Node& node, Seconds finish) {
            const Delivery& delivery = p.deliveries[static_cast<std::size_t>(node.deliveryIndex)];
            const auto age = static_cast<double>(finish - delivery.orderTime);
            total += age * age;
        };
        if (detail::isPool(p, u)) {
            for (int nodeIndex : m) {
                const Node& node = p.nodes[static_cast<std::size_t>(nodeIndex)];
                if (!node.pickup) charge(node, kUnassignedFinish);
            }
            return total;
        }
        detail::walkRoute(p, u, m, [&](int nodeIndex, Seconds arrival) {
            const Node& node = p.nodes[static_cast<std::size_t>(nodeIndex)];
            if (!node.pickup)
                charge(node, std::max(arrival, node.minStartTime) + node.serviceDuration);
        });
        return total;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_SQUARED_ORDER_AGE_COST_HPP
