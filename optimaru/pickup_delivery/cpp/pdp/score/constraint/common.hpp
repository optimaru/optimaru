#ifndef PDP_SCORE_CONSTRAINT_COMMON_HPP
#define PDP_SCORE_CONSTRAINT_COMMON_HPP

#include <algorithm>
#include <cstdint>
#include <memory>
#include <numeric>
#include <vector>

#include "pdp/model/domain.hpp"
#include "pdp/score/calculation/score_calculator.hpp"
#include "pdp/score/constraint/route_walks.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace pdp {

// Bases and helpers of the constraint components. A unit is a vehicle and its members are its stops
// in route order. The constraints on one route derive from detail::PerVehicleConstraint;
// requiredVehicleCost and squaredOrderAgeCost also evaluate the unassigned list. pairedRequestCost,
// sameVehicleCost, pickupBeforeDropoffCost and unassignedRequestsCost are globals over the requests
// (RequestCouplingConstraint below), requestGroupCost over the groups.
//
// A component must not read the derived fields of a stop (vehicleIndex, arrivalTime): they describe
// the routes as last scored, not the candidate. The figures of a route come from the shared
// RouteWalks, or from walkRoute below, which computes the arrivals from the member order.
//
// Docs: docs/adding-a-cost.md and optimaru/score/constraint/constraint_assembly.hpp.

using DecomposedCalculator = optimaru::DecomposedObjective<PdpRoutePlan>;
using ConstraintAssembly = optimaru::ConstraintAssembly<PdpRoutePlan>;
using PdpUnitConstraint = optimaru::UnitConstraint<PdpRoutePlan>;
using PdpGlobalConstraint = optimaru::GlobalConstraint<PdpRoutePlan>;

namespace detail {

struct RouteMetrics {
    Seconds driving = 0;
    Seconds endTime = 0;
    Seconds latency = 0;
};

// The list after the vehicles, which holds the unassigned stops.
inline bool isPool(const PdpRoutePlan& plan, int unit) {
    return unit >= static_cast<int>(plan.vehicles.size());
}

// Base of the per-vehicle components. It evaluates the vehicles (scoped_units()) and never the
// unassigned list, which matters for a literal offset (clip = false): that charges every evaluated
// unit, idle vehicles included.
//
// costsNothingOn() names the vehicles whose cost is 0 whatever their route (a limit not set); the
// scope leaves them out, so nothing asks the component there. With a literal offset every vehicle
// stays in. constraint_costs() reports every vehicle either way (reported_units()).
//
// A subclass with its own on_reset() calls this one last when its costsNothingOn() reads state that
// on_reset() sets.
struct PerVehicleConstraint : PdpUnitConstraint {
    using PdpUnitConstraint::PdpUnitConstraint;

    void on_reset(const PdpRoutePlan& plan) override {
        all_.resize(plan.vehicles.size());
        std::iota(all_.begin(), all_.end(), 0);
        vehicles_.clear();
        const bool narrow = offset == 0.0 || clip;
        for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
            if (!narrow || !costsNothingOn(plan.vehicles[v]))
                vehicles_.push_back(static_cast<int>(v));
        }
    }
    const std::vector<int>* scoped_units() const override { return &vehicles_; }
    const std::vector<int>* reported_units() const override { return &all_; }

protected:
    // True when the cost is 0 on this vehicle whatever its route.
    virtual bool costsNothingOn(const Vehicle& /*vehicle*/) const { return false; }

private:
    std::vector<int> all_;       // every vehicle: the scope constraint_costs() reports
    std::vector<int> vehicles_;  // the vehicles evaluated
};

// A per-vehicle component that reads its cost off the figures of a route (RouteWalks): cost() and
// the move previews are Cost::of() them.
template <typename Cost>
struct RouteWalksConstraint : PerVehicleConstraint {
    using PerVehicleConstraint::PerVehicleConstraint;

    const char* shared_context_key() const override { return RouteWalks::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<RouteWalks>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        walks_ = &optimaru::shared_context_as<RouteWalks>(context);
    }
    void on_reset(const PdpRoutePlan& plan) override {
        PerVehicleConstraint::on_reset(plan);
        walks_->prepare(plan);
    }

    double cost(const PdpRoutePlan& plan, int unit,
                const std::vector<int>& members) const override {
        if (isPool(plan, unit)) return 0.0;
        return static_cast<double>(Cost::of(plan.vehicles[unit], walks_->holding(unit, members)));
    }
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const PdpRoutePlan& plan, int unit, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        out = isPool(plan, unit)
                      ? 0.0
                      : static_cast<double>(Cost::of(plan.vehicles[unit],
                                                     walks_->candidate(unit, pieces, count)));
        return true;
    }

private:
    RouteWalks* walks_ = nullptr;
};

// The arrivals of one route, computed from its member order:
//   arrival   = previous departure + driving time
//   departure = max(arrival, minStartTime) + serviceDuration
// Calls onNode(nodeIndex, arrival) in order. Returns the driving seconds of the route, the leg to
// the end depot included (0 for an empty route).
template <typename F>
inline Seconds walkRoute(const PdpRoutePlan& plan, int vehicleIndex,
                         const std::vector<int>& members, F&& onNode) {
    if (members.empty()) return 0;
    const Vehicle& vehicle = plan.vehicles[vehicleIndex];
    Seconds previousDeparture = vehicle.departureTime;
    int previousLocation = vehicle.startLocationIndex;
    Seconds driving = 0;
    for (int nodeIndex : members) {
        const Node& node = plan.nodes[static_cast<std::size_t>(nodeIndex)];
        const Seconds leg = plan.drivingTime(vehicle, previousLocation, node.locationIndex);
        const Seconds arrival = previousDeparture + leg;
        driving += leg;
        onNode(nodeIndex, arrival);
        previousDeparture = std::max(arrival, node.minStartTime) + node.serviceDuration;
        previousLocation = node.locationIndex;
    }
    driving += vehicle.endLeg(plan.durationsOf(vehicle), previousLocation);
    return driving;
}

// Driving meters of the route, the leg to the end depot included (0 for an empty route).
inline Meters routeMeters(const PdpRoutePlan& plan, int vehicleIndex,
                          const std::vector<int>& members) {
    if (members.empty()) return 0;
    const Vehicle& vehicle = plan.vehicles[vehicleIndex];
    const Matrix& meters = plan.distancesOf(vehicle);
    int previousLocation = vehicle.startLocationIndex;
    Meters total = 0;
    for (int nodeIndex : members) {
        const int location = plan.nodes[static_cast<std::size_t>(nodeIndex)].locationIndex;
        total += meters[static_cast<std::size_t>(previousLocation)]
                       [static_cast<std::size_t>(location)];
        previousLocation = location;
    }
    return total + vehicle.endLeg(meters, previousLocation);
}

// Driving, end time and latency of one route.
inline RouteMetrics routeMetrics(const PdpRoutePlan& plan, int vehicleIndex,
                                 const std::vector<int>& members) {
    const Vehicle& vehicle = plan.vehicles[vehicleIndex];
    RouteMetrics metrics{0, vehicle.departureTime, 0};
    if (members.empty()) return metrics;
    Seconds previousDeparture = vehicle.departureTime;
    int previousLocation = vehicle.startLocationIndex;
    for (int nodeIndex : members) {
        const Node& node = plan.nodes[static_cast<std::size_t>(nodeIndex)];
        const Seconds leg = plan.drivingTime(vehicle, previousLocation, node.locationIndex);
        const Seconds arrival = previousDeparture + leg;
        metrics.driving += leg;
        metrics.latency += std::max<Seconds>(0, arrival - vehicle.departureTime);
        previousDeparture = std::max(arrival, node.minStartTime) + node.serviceDuration;
        previousLocation = node.locationIndex;
    }
    // An open route ends at the departure from its last stop, a closed one at the arrival at its
    // end depot.
    const Seconds endLeg = vehicle.endLeg(plan.durationsOf(vehicle), previousLocation);
    metrics.driving += endLeg;
    metrics.endTime = previousDeparture + endLeg;
    return metrics;
}

inline double haversineMeters(const Location& a, const Location& b) {
    constexpr double earthRadius = 6371000.0;
    constexpr double pi = 3.14159265358979323846;
    const double lat1 = a.latitude * pi / 180.0;
    const double lat2 = b.latitude * pi / 180.0;
    const double dlat = lat2 - lat1;
    const double dlon = (b.longitude - a.longitude) * pi / 180.0;
    const double h = std::sin(dlat / 2.0) * std::sin(dlat / 2.0) +
                     std::cos(lat1) * std::cos(lat2) * std::sin(dlon / 2.0) * std::sin(dlon / 2.0);
    return 2.0 * earthRadius * std::asin(std::sqrt(std::min(1.0, h)));
}

}  // namespace detail

// Base of the constraints on the two stops of a request: the sum of requestCost() over the
// requests. RouteWalks says where the stops are and which requests a change or a previewed move
// touches; only those are priced again.
struct RequestCouplingConstraint : PdpGlobalConstraint {
    using PdpGlobalConstraint::PdpGlobalConstraint;

    // The cost of one request, given the places of its two stops (unit -1 = in no route). It must
    // depend on its arguments only: a preview asks it for places the request does not have.
    virtual std::int64_t requestCost(const PdpRoutePlan& plan, const Delivery& delivery,
                                     int pickupUnit, int pickupPosition, int dropoffUnit,
                                     int dropoffPosition) const = 0;

    const char* shared_context_key() const override { return detail::RouteWalks::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<detail::RouteWalks>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        walks_ = &optimaru::shared_context_as<detail::RouteWalks>(context);
    }

    void reset(const PdpRoutePlan& plan,
               const std::vector<std::vector<int>>& /*members_per_unit*/) override {
        walks_->prepare(plan);
        plan_ = &plan;
        seen_ = kNone;
    }
    // RouteWalks marks the changed lists; cost() asks it what moved.
    void on_unit_changed(const PdpRoutePlan& /*plan*/, int /*unit*/,
                         const std::vector<int>& /*members*/) override {}

    double cost() const override {
        const std::uint64_t now = walks_->version();
        if (seen_ != now) {
            if (seen_ != kNone && seen_ + 1 == now) {
                total_ += changeOf(walks_->lastMoved());
            } else {
                total_ = 0;
                for (std::size_t d = 0; d < plan_->deliveries.size(); ++d)
                    total_ += costAt(static_cast<int>(d), walks_->placesOf(static_cast<int>(d)));
            }
            seen_ = now;
        }
        return static_cast<double>(total_);
    }

    bool supports_preview() const override { return true; }
    double preview_cost(const PdpRoutePlan& /*plan*/, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        const double now = cost();
        return now + static_cast<double>(changeOf(walks_->moved(changes, count)));
    }
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_preview_cost(const PdpRoutePlan& plan, const optimaru::PreviewedUnit* changes,
                                int count, double& out) const override {
        out = preview_cost(plan, changes, count);
        return true;
    }

private:
    static constexpr std::uint64_t kNone = ~std::uint64_t{0};

    std::int64_t costAt(int delivery, const detail::RequestPlaces& at) const {
        return requestCost(*plan_, plan_->deliveries[static_cast<std::size_t>(delivery)],
                           at.pickupUnit, at.pickupPosition, at.dropoffUnit, at.dropoffPosition);
    }
    std::int64_t changeOf(const std::vector<detail::RouteWalks::MovedRequest>& moved) const {
        std::int64_t change = 0;
        for (const detail::RouteWalks::MovedRequest& request : moved)
            change += costAt(request.delivery, request.after) -
                      costAt(request.delivery, request.before);
        return change;
    }

    detail::RouteWalks* walks_ = nullptr;
    const PdpRoutePlan* plan_ = nullptr;
    mutable std::uint64_t seen_ = kNone;  // the version total_ stands for
    mutable std::int64_t total_ = 0;
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_COMMON_HPP
