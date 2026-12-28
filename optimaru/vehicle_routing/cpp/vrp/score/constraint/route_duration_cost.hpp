#ifndef VRP_SCORE_CONSTRAINT_ROUTE_DURATION_COST_HPP
#define VRP_SCORE_CONSTRAINT_ROUTE_DURATION_COST_HPP

#include "vrp/score/constraint/route_sums.hpp"

namespace vrp {

// How long each route takes. Per used vehicle: route end - departure time, in seconds. The end is
// the arrival at the end depot, or the departure from the last visit.
struct RouteDurationCost final : detail::MeasuredUnitConstraint<RouteDurationCost> {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit RouteDurationCost(double weight = kDefaultWeight)
        : MeasuredUnitConstraint("routeDurationCost", weight, kDefaultLevel) {}
    bool measure(const detail::RouteSumsContext::Route& route, std::int64_t& out) const {
        out = 0;
        if (route.empty()) return true;
        Seconds end = 0;
        if (!route.end(end)) return false;
        out = end - route.vehicle().departureTime;
        return true;
    }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u) || m.empty()) return 0;
        return static_cast<double>(detail::routeMetrics(p, u, m).endTime -
                                   p.vehicles[u].departureTime);
    }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_ROUTE_DURATION_COST_HPP
