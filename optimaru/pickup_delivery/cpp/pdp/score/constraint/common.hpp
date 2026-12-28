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

// ---------------------------------------------------------------------------
// The constraint components
// ---------------------------------------------------------------------------
// The PDPTW constraints, one small component each on the engine's
// DecomposedObjective. Every solve is scored on an assembly of them: the
// default one (pdp/constraints.hpp) or the caller's. ScoreCalculator::score is
// the full recompute the default assembly is checked against.
//
// Unit choice: with the sequence shape the calculator's unit is one list,
// i.e. one vehicle; members are its nodes IN ROUTE ORDER. The solution
// traits expose the unassigned pool as one extra list after the vehicles, so every
// per-route component steps over it (detail::isPool) and evaluates the
// vehicles only (detail::PerVehicleConstraint); requiredVehicleCost and
// squaredOrderAgeCost price the pool too and evaluate every list.
//
// The per-route constraints run as UnitConstraints. The three coupling constraints relate
// a request's pickup to its dropoff — which may sit in different routes, which
// is the whole point of the rule — and unassignedRequestsCost counts requests
// in no route at all, so those four are GlobalConstraints
// (RequestCouplingConstraint below).
//
// A component never reads the Node derived fields (vehicleIndex,
// arrivalTime): they describe the routes as they were last scored, not the
// candidate the engine asks about. The figures of a route come from the shared
// RouteWalks (RouteWalksConstraint below), or from walkRoute, which re-derives
// the arrival chain from the unit's own member order.
//
// Naming: one header per component, named after its struct
// (MaxTravelTimeCost -> max_travel_time_cost.hpp). The registry name is the
// struct name with a lower-case first letter ("maxTravelTimeCost"); Python
// sees it through python_name() ("max_travel_time_cost").
//
// Defaults: each component declares them once, as static constexpr
// kDefaultWeight / kDefaultLevel passed to the base constructor. They are
// assembly-time metadata, not part of the cost. Override them per instance
// with the constructor's weight argument or the mutable `level` / `weight` /
// `exponent` / `offset` / `clip` (validated setters set_weight / set_level /
// set_exponent / set_offset / set_clip), or by name through ConstraintAssembly.
// Read the level with `is_hard()` or `level`. A name may be held several times
// (ConstraintAssembly::add_instances): each instance has its own knobs and the
// instances add up.
//
// Score levels: hard, medium, soft. The medium level (unassignedRequestsCost) is
// folded into the engine's Score by the calculator as
// `soft = medium * kMediumUnit + soft` (kMediumFold in domain.hpp), so a
// medium weight is in medium units: weight 1 = one medium unit per minute.
// The three coupling constraints and requiredVehicleCost default to
// ScoreCalculator::kCouplingPenalty, which is far above a typical lateness so
// the search repairs broken pairs before polishing time windows;
// pinnedStopsCost defaults to ScoreCalculator::kPinnedPenalty. The opt-in
// objectives (enclosingCircleRadiusCost, routeDurationCost, latencyCost,
// squaredOrderAgeCost) default to weight 0.
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/adding-a-cost.md. The default assembly scores bit-for-bit
// like ScoreCalculator::score on a plan without route policies.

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

// Is this list the virtual unassigned pool rather than a real vehicle?
inline bool isPool(const PdpRoutePlan& plan, int unit) {
    return unit >= static_cast<int>(plan.vehicles.size());
}

// The base of every per-vehicle component: a unit constraint that EVALUATES
// the vehicles and not the pool list (scoped_units() = 0 .. vehicles - 1, set
// at reset). The pool's cost is 0 either way, so no score changes; what the
// scope decides is where the literal offset formula (clip = false) charges
// shape_cost(0 - offset): every vehicle, an idle one included, and never the
// pool, which is no vehicle. constraint_costs() reports the scope as
// "units", so the Python score() charges the same vehicles. The two
// components that DO price the pool (requiredVehicleCost,
// squaredOrderAgeCost) stay on PdpUnitConstraint.
//
// A component whose cost is 0 on a vehicle whatever its route (a limit the
// vehicle does not set) says so in costsNothingOn(); the scope then leaves
// that vehicle out, so no move or preview asks the component there. That
// changes no score while the shaping gives 0 for a raw 0 (offset 0, or the
// threshold: clip), which is checked at every reset; with a literal offset
// every vehicle stays in the scope. constraint_costs() reports every vehicle
// either way (reported_units()). A component that needs its own on_reset()
// calls this one last when costsNothingOn() reads what it sets up.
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
    // True when the component costs 0 on this vehicle whatever route it drives.
    virtual bool costsNothingOn(const Vehicle& /*vehicle*/) const { return false; }

private:
    std::vector<int> all_;       // every vehicle: the scope constraint_costs() reports
    std::vector<int> vehicles_;  // the vehicles evaluated
};

// A per-vehicle component whose raw cost is read off the figures of a route
// (RouteWalks): its cost() and its answer to a move preview are Cost::of()
// them.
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

// The arrival chain of one route, re-derived from its member order:
//   arrival      = previous departure + drivingTime(previous -> this)
//   departure    = max(arrival, minStartTime) + serviceDuration
// Calls onNode(nodeIndex, arrival) in order and returns the driving time of
// the whole route, start depot -> nodes... and on to the end depot when the
// route has one (0 for an empty route).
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

// The driving meters of the route, start depot -> nodes... and on to the end
// depot when the route has one (0 for an empty route).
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

// The driving, the end time and the summed latency of one route, for a
// component that needs them beside what RouteWalks does not keep.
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
    // An open route ends at its last stop's departure; a closed one after
    // the drive to its end depot.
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

// ---------------------------------------------------------------------------
// Request-coupling global constraints
// ---------------------------------------------------------------------------
// Shared base of the constraints that judge the two stops of a request
// together: requestCost() of every request, summed. Where the stops are comes
// from RouteWalks, which also says which requests a change or a previewed
// move touches: only those are priced again.
struct RequestCouplingConstraint : PdpGlobalConstraint {
    using PdpGlobalConstraint::PdpGlobalConstraint;

    // The penalty units of one request given where its two nodes sit
    // (unit == -1 means "in no route"). A function of its arguments: it is
    // asked for places a request does not have (a previewed move).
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
    // The context marks the changed lists; cost() asks it what moved.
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
