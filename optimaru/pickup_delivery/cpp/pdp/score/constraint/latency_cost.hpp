#ifndef PDP_SCORE_CONSTRAINT_LATENCY_COST_HPP
#define PDP_SCORE_CONSTRAINT_LATENCY_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Soft, weight 0 (opt-in, default_enabled = false): latencyCost — how long
// the stops wait for their vehicle. Raw cost per vehicle = the sum over its
// stops of max(0, arrival - departureTime) in seconds; 0 for an unused
// vehicle (and for the pool list).
struct LatencyCost final : detail::RouteWalksConstraint<LatencyCost> {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LatencyCost(double weight = kDefaultWeight)
        : detail::RouteWalksConstraint<LatencyCost>("latencyCost", weight, kDefaultLevel) {}
    static std::int64_t of(const Vehicle& /*vehicle*/, const detail::RouteWalks::Totals& route) {
        return route.latency;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_LATENCY_COST_HPP
