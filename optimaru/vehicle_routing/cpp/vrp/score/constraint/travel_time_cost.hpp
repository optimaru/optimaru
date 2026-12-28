#ifndef VRP_SCORE_CONSTRAINT_TRAVEL_TIME_COST_HPP
#define VRP_SCORE_CONSTRAINT_TRAVEL_TIME_COST_HPP

#include "vrp/score/constraint/route_sums.hpp"

namespace vrp {

// Driving time. Per vehicle: the seconds of its route, the leg to the end depot included. Previewed
// in O(pieces) from the shared driving sums.
struct TravelTimeCost final : detail::SummedUnitConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit TravelTimeCost(double weight = kDefaultWeight)
        : SummedUnitConstraint("travelTimeCost", weight, kDefaultLevel) {}

    bool piecewise_cost(const VehicleRoutePlan& plan, int unit, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        if (detail::isPool(plan, unit)) {
            out = 0.0;
            return true;
        }
        out = static_cast<double>(sums_->travelSeconds(unit, pieces, count));
        return true;
    }

    int preview_term() const override { return detail::RouteSumsContext::kTravelTerm; }

    double cost(const VehicleRoutePlan& plan, int unit,
                const std::vector<int>& members) const override {
        if (detail::isPool(plan, unit)) return 0.0;
        return static_cast<double>(detail::walkRoute(plan, unit, members, [](int, Seconds) {}));
    }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_TRAVEL_TIME_COST_HPP
