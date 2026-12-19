#ifndef VRP_CONSTRAINTS_MAX_END_TIME_COST_HPP
#define VRP_CONSTRAINTS_MAX_END_TIME_COST_HPP

#include "vrp/constraints/route_sums.hpp"

namespace vrp {

// Hard, weight 1: maxEndTimeCost -- the minutes a visit's service runs past
// the end of its time window (Visit::maxEndTime), rounded up. Measured from
// the ARRIVAL time rather than the start of service. Raw cost per vehicle = the sum over its visits
// of ceil(max(0, arrival + service - maxEndTime) / 60 s); 0 = every service finishes in its window
// (the pool list costs 0). A visit with several windows (Visit::timeWindows)
// is on time when its arrival meets one window's end, and late against the
// last one otherwise. The vehicle's own end time is vehicleMaxEndTimeCost.
//
// Previewed from the shared sums. On a plan where no visit waits for its
// window, every service on the candidate route finishes before its earliest
// deadline when the route's own finish time does, which settles most
// previews at once (a plan with a break, or a visit with several windows,
// counts as one with waiting). Otherwise, on a plan without breaks whose
// visits have one window each, the candidate route is timed piece by piece
// with the time-window segments of the pieces (RouteSumsContext::timedWalk):
// O(1) per piece that is on time, and a late piece is walked only up to the
// point where its arrival times rejoin the ones it has now. A plan with
// breaks or several windows on a visit is previewed by walking the
// written-out route (cost()), still exact.
struct MaxEndTimeCost final : detail::SummedUnitConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxEndTimeCost(double weight = kDefaultWeight)
        : SummedUnitConstraint("maxEndTimeCost", weight, kDefaultLevel) {}

    void on_reset(const VehicleRoutePlan& plan) override {
        SummedUnitConstraint::on_reset(plan);
        sums_->requireMinEnd();
        sums_->requireLateness();
    }

    bool piecewise_cost(const VehicleRoutePlan& plan, int unit, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        if (detail::isPool(plan, unit)) {
            out = 0.0;
            return true;
        }
        if (sums_->noWaiting()) {
            const detail::RouteSumsContext::PieceWalk walk =
                    sums_->walk(unit, pieces, count, /*withMinEnd=*/true);
            const Seconds finish = plan.vehicles[unit].departureTime + walk.drive + walk.service;
            if (!walk.any || finish <= walk.minEnd) {
                out = 0.0;
                return true;
            }
        }
        if (!sums_->timed()) return false;
        out = static_cast<double>(
                sums_->timedWalk(unit, pieces, count, /*withLateness=*/true).lateMinutes);
        return true;
    }

    double cost(const VehicleRoutePlan& plan, int unit,
                const std::vector<int>& members) const override {
        if (detail::isPool(plan, unit)) return 0.0;  // no arrival times there
        std::int64_t late = 0;
        detail::walkRoute(plan, unit, members, [&](int visitIndex, Seconds arrival) {
            // Visit.roundDurationToNextOrEqualMinutes.
            const Seconds over = plan.visits[visitIndex].overrun(arrival);
            if (over > 0) late += (over + 59) / 60;
        });
        return static_cast<double>(late);
    }
};

}  // namespace vrp

#endif  // VRP_CONSTRAINTS_MAX_END_TIME_COST_HPP
