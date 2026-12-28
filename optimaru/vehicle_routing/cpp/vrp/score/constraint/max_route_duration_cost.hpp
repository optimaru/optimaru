#ifndef VRP_SCORE_CONSTRAINT_MAX_ROUTE_DURATION_COST_HPP
#define VRP_SCORE_CONSTRAINT_MAX_ROUTE_DURATION_COST_HPP

#include "vrp/score/constraint/route_sums.hpp"

namespace vrp {

// Working time over the limit. Per vehicle with maxRouteDuration > 0: max(0, route end - departure
// time - maxRouteDuration) seconds. The end is the arrival at the end depot, or the departure from
// the last visit.
struct MaxRouteDurationCost final : detail::MeasuredUnitConstraint<MaxRouteDurationCost> {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxRouteDurationCost(double weight = kDefaultWeight)
        : MeasuredUnitConstraint("maxRouteDurationCost", weight, kDefaultLevel) {}

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override {
        return vehicle.maxRouteDuration <= 0;
    }

public:
    bool measure(const detail::RouteSumsContext::Route& route, std::int64_t& out) const {
        const Vehicle& vehicle = route.vehicle();
        out = 0;
        if (vehicle.maxRouteDuration <= 0 || route.empty()) return true;
        Seconds end = 0;
        if (!route.end(end)) return false;
        out = std::max<Seconds>(0, end - vehicle.departureTime - vehicle.maxRouteDuration);
        return true;
    }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u) || p.vehicles[u].maxRouteDuration <= 0) return 0;
        const auto x = detail::routeMetrics(p, u, m);
        return static_cast<double>(std::max<Seconds>(
                0, x.endTime - p.vehicles[u].departureTime - p.vehicles[u].maxRouteDuration));
    }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_MAX_ROUTE_DURATION_COST_HPP
