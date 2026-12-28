#ifndef PDP_SCORE_CONSTRAINT_PINNED_STOPS_COST_HPP
#define PDP_SCORE_CONSTRAINT_PINNED_STOPS_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Routes that do not start with their vehicle's pinnedNodeIndices, in order. Per vehicle: the
// positions i below the pinned count whose stop is not the i-th pinned one. The rest of the route
// is free. Because of this cost no move operator has to know about pinning. A pinned pickup also
// keeps its request on the vehicle, through sameVehicleCost.
struct PinnedStopsCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = static_cast<double>(ScoreCalculator::kPinnedPenalty);
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit PinnedStopsCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("pinnedStopsCost", weight, kDefaultLevel) {}

    double cost(const PdpRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;
        const std::vector<int>& pinned = p.vehicles[u].pinnedNodeIndices;
        double misplaced = 0;
        for (std::size_t i = 0; i < pinned.size(); ++i) {
            if (i >= m.size() || m[i] != pinned[i]) misplaced += 1;
        }
        return misplaced;
    }

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override {
        return vehicle.pinnedNodeIndices.empty();
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_PINNED_STOPS_COST_HPP
