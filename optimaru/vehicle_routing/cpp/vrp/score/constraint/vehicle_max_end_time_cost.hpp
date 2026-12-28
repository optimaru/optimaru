#ifndef VRP_SCORE_CONSTRAINT_VEHICLE_MAX_END_TIME_COST_HPP
#define VRP_SCORE_CONSTRAINT_VEHICLE_MAX_END_TIME_COST_HPP

#include "vrp/score/constraint/route_sums.hpp"

namespace vrp {

// Routes that end after the vehicle's own deadline (a visit's window is maxEndTimeCost). Per
// vehicle with maxEndTime > 0: max(0, route end - maxEndTime) seconds; an empty route ends at its
// departure time. Previewed in O(pieces) from the time-window segments (vrp::timeRoute); with
// breaks or several windows on a visit, the written-out route is walked.
struct VehicleMaxEndTimeCost final : detail::SummedUnitConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit VehicleMaxEndTimeCost(double weight = kDefaultWeight)
        : SummedUnitConstraint("vehicleMaxEndTimeCost", weight, kDefaultLevel) {}

    bool piecewise_cost(const VehicleRoutePlan& plan, int unit, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        if (detail::isPool(plan, unit)) {
            out = 0.0;
            return true;
        }
        std::int64_t over = 0;
        if (!sums_->vehicleEndOver(unit, pieces, count, over)) return false;
        out = static_cast<double>(over);
        return true;
    }
    int preview_term() const override { return detail::RouteSumsContext::kVehicleEndTerm; }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u) || p.vehicles[u].maxEndTime <= 0) return 0;
        return static_cast<double>(std::max<Seconds>(
                0, detail::routeMetrics(p, u, m).endTime - p.vehicles[u].maxEndTime));
    }

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override { return vehicle.maxEndTime <= 0; }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_VEHICLE_MAX_END_TIME_COST_HPP
