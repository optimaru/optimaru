#ifndef VRP_SCORE_CONSTRAINT_MAX_END_TIME_COST_HPP
#define VRP_SCORE_CONSTRAINT_MAX_END_TIME_COST_HPP

#include "vrp/score/constraint/route_sums.hpp"

namespace vrp {

// Lateness of the visits. Per vehicle: the sum over its visits of ceil(max(0, arrival + service -
// maxEndTime) / 60 s), measured from the arrival, not the service start. A visit with several
// windows is on time when it meets one window's end, else late against the last. The vehicle's own
// end time is vehicleMaxEndTimeCost.
//
// Previews time the candidate route from the time-window segments of its pieces (vrp::timeRoute),
// O(1) per piece that is on time. On a plan where nothing waits, comparing the route's finish with
// its earliest deadline settles most of them. With breaks or several windows on a visit they walk
// the written-out route.
struct MaxEndTimeCost final : detail::SummedUnitConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxEndTimeCost(double weight = kDefaultWeight)
        : SummedUnitConstraint("maxEndTimeCost", weight, kDefaultLevel) {}

    void on_reset(const VehicleRoutePlan& plan) override {
        SummedUnitConstraint::on_reset(plan);
        sums_->requireLateness();
    }

    bool piecewise_cost(const VehicleRoutePlan& plan, int unit, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        if (detail::isPool(plan, unit)) {
            out = 0.0;
            return true;
        }
        std::int64_t late = 0;
        if (!sums_->lateMinutes(unit, pieces, count, late)) return false;
        out = static_cast<double>(late);
        return true;
    }
    int preview_term() const override { return detail::RouteSumsContext::kLatenessTerm; }

    double cost(const VehicleRoutePlan& plan, int unit,
                const std::vector<int>& members) const override {
        if (detail::isPool(plan, unit)) return 0.0;  // no arrival times there
        std::int64_t late = 0;
        detail::walkRoute(plan, unit, members, [&](int visitIndex, Seconds arrival) {
            const Seconds over = plan.visits[visitIndex].overrun(arrival);
            if (over > 0) late += (over + 59) / 60;
        });
        return static_cast<double>(late);
    }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_MAX_END_TIME_COST_HPP
