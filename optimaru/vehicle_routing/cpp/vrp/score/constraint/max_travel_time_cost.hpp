#ifndef VRP_SCORE_CONSTRAINT_MAX_TRAVEL_TIME_COST_HPP
#define VRP_SCORE_CONSTRAINT_MAX_TRAVEL_TIME_COST_HPP

#include "vrp/score/constraint/route_sums.hpp"

namespace vrp {

// Driving time over the limit. Per vehicle with maxTravelTime > 0: max(0, driving seconds -
// maxTravelTime), the leg to the end depot included.
struct MaxTravelTimeCost final : detail::MeasuredUnitConstraint<MaxTravelTimeCost> {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxTravelTimeCost(double weight = kDefaultWeight)
        : MeasuredUnitConstraint("maxTravelTimeCost", weight, kDefaultLevel) {}

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override {
        return vehicle.maxTravelTime <= 0;
    }

public:
    bool measure(const detail::RouteSumsContext::Route& route, std::int64_t& out) const {
        const Seconds limit = route.vehicle().maxTravelTime;
        out = limit <= 0 ? 0 : std::max<std::int64_t>(0, route.travelSeconds() - limit);
        return true;
    }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u) || p.vehicles[u].maxTravelTime <= 0) return 0;
        return static_cast<double>(std::max<Seconds>(
                0, detail::routeMetrics(p, u, m).driving - p.vehicles[u].maxTravelTime));
    }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_MAX_TRAVEL_TIME_COST_HPP
