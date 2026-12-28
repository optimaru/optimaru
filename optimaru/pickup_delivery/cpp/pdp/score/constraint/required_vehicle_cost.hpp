#ifndef PDP_SCORE_CONSTRAINT_REQUIRED_VEHICLE_COST_HPP
#define PDP_SCORE_CONSTRAINT_REQUIRED_VEHICLE_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Requests off the vehicle they are bound to (Delivery::requiredVehicleIndex). Per list: 2 per
// bound pickup on another vehicle, 1 per bound pickup in the unassigned list. So a request with no
// place on its vehicle stays unassigned rather than ride another one. Its place on the route is
// free.
struct RequiredVehicleCost final : PdpUnitConstraint {
    static constexpr double kDefaultWeight = static_cast<double>(ScoreCalculator::kCouplingPenalty);
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RequiredVehicleCost(double weight = kDefaultWeight)
        : PdpUnitConstraint("requiredVehicleCost", weight, kDefaultLevel) {}

    // Not evaluated on a plan that binds no request.
    void on_reset(const PdpRoutePlan& plan) override {
        idle_ = (offset == 0.0 || clip) &&
                std::none_of(plan.deliveries.begin(), plan.deliveries.end(),
                             [](const Delivery& d) { return d.requiredVehicleIndex >= 0; });
    }
    const std::vector<int>* scoped_units() const override { return idle_ ? &none_ : nullptr; }
    const std::vector<int>* reported_units() const override { return nullptr; }

    double cost(const PdpRoutePlan& p, int u, const std::vector<int>& m) const override {
        double misplaced = 0;
        for (int nodeIndex : m) {
            const Node& node = p.nodes[static_cast<std::size_t>(nodeIndex)];
            const int required =
                    p.deliveries[static_cast<std::size_t>(node.deliveryIndex)].requiredVehicleIndex;
            if (node.pickup && required >= 0 && required != u)
                misplaced += detail::isPool(p, u) ? 1 : 2;
        }
        return misplaced;
    }

private:
    bool idle_ = false;
    std::vector<int> none_;
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_REQUIRED_VEHICLE_COST_HPP
