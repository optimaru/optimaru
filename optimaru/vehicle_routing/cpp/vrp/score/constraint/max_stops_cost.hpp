#ifndef VRP_SCORE_CONSTRAINT_MAX_STOPS_COST_HPP
#define VRP_SCORE_CONSTRAINT_MAX_STOPS_COST_HPP

#include "vrp/score/constraint/route_sums.hpp"

namespace vrp {

// Hard, weight 1: maxStopsCost -- visits on a route beyond Vehicle::maxStops.
// Raw cost per vehicle = max(0, visits on the route - maxStops) while
// maxStops > 0, reload stops (Visit::reload) not counted; 0 = within the
// limit, or no limit set (the pool list costs 0).
struct MaxStopsCost final : detail::MeasuredUnitConstraint<MaxStopsCost> {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxStopsCost(double weight = kDefaultWeight)
        : MeasuredUnitConstraint("maxStopsCost", weight, kDefaultLevel) {}

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override { return vehicle.maxStops <= 0; }

public:
    // Reload stops do not count, and the route's visit count holds them: no
    // measure on such a plan (cost() reads the written-out route). Set before
    // the base registers the measure, which asks measurable().
    void on_reset(const VehicleRoutePlan& plan) override {
        reloads_ = plan.hasReloads();
        MeasuredUnitConstraint::on_reset(plan);
    }
    bool measurable(const VehicleRoutePlan& /*plan*/) const { return !reloads_; }

    // The visits of the candidate route, from its pieces. A plan with reload
    // stops (which do not count) has the route written out.
    bool measure(const detail::RouteSumsContext::Route& route, std::int64_t& out) const {
        const int limit = route.vehicle().maxStops;
        if (limit <= 0) {
            out = 0;
            return true;
        }
        if (reloads_) return false;
        out = std::max<std::int64_t>(0, route.visits() - limit);
        return true;
    }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u) || p.vehicles[u].maxStops <= 0) return 0;
        int stops = 0;
        for (int i : m) stops += p.visits[static_cast<std::size_t>(i)].reload ? 0 : 1;
        return static_cast<double>(std::max(0, stops - p.vehicles[u].maxStops));
    }

private:
    bool reloads_ = false;  // the plan holds reload stops (VehicleRoutePlan::hasReloads)
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_MAX_STOPS_COST_HPP
