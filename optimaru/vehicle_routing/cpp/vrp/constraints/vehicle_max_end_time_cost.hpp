#ifndef VRP_CONSTRAINTS_VEHICLE_MAX_END_TIME_COST_HPP
#define VRP_CONSTRAINTS_VEHICLE_MAX_END_TIME_COST_HPP

#include "vrp/constraints/route_sums.hpp"

namespace vrp {

// Hard, weight 1: vehicleMaxEndTimeCost -- how far the route ends after
// Vehicle::maxEndTime (the vehicle's own deadline; a visit's window is
// maxEndTimeCost). Raw cost per vehicle = max(0, route end time -
// maxEndTime) seconds while maxEndTime > 0, where an empty route ends at its
// departure time; 0 = back in time, or no limit set (the pool list costs 0).
// Previewed in O(pieces) on a plan without breaks whose visits have one
// window each: the candidate route's end follows from the time-window
// segments of its pieces (RouteSumsContext::timedWalk); otherwise the
// written-out route is walked (cost()). The monolithic calculators
// (ScoreCalculator::score, VehicleRoutingIncrementalScoreCalculator) score
// the same rule at the same weight and level, so Solver::solve(plan) prices a
// vehicle's deadline too.
struct VehicleMaxEndTimeCost final : detail::SummedUnitConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit VehicleMaxEndTimeCost(double weight = kDefaultWeight)
        : SummedUnitConstraint("vehicleMaxEndTimeCost", weight, kDefaultLevel) {}

    bool piecewise_cost(const VehicleRoutePlan& plan, int unit, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        if (detail::isPool(plan, unit) || plan.vehicles[unit].maxEndTime <= 0) {
            out = 0.0;
            return true;
        }
        if (!sums_->timed()) return false;
        const Seconds end = sums_->timedWalk(unit, pieces, count, /*withLateness=*/false).end;
        out = static_cast<double>(std::max<Seconds>(0, end - plan.vehicles[unit].maxEndTime));
        return true;
    }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u) || p.vehicles[u].maxEndTime <= 0) return 0;
        return static_cast<double>(std::max<Seconds>(
                0, detail::routeMetrics(p, u, m).endTime - p.vehicles[u].maxEndTime));
    }

protected:
    // A vehicle without a deadline is never late: no move or preview asks it.
    bool costsNothingOn(const Vehicle& vehicle) const override { return vehicle.maxEndTime <= 0; }
};

}  // namespace vrp

#endif  // VRP_CONSTRAINTS_VEHICLE_MAX_END_TIME_COST_HPP
