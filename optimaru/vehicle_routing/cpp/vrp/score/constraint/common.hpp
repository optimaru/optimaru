#ifndef VRP_SCORE_CONSTRAINT_COMMON_HPP
#define VRP_SCORE_CONSTRAINT_COMMON_HPP

#include <algorithm>
#include <cstdint>
#include <numeric>
#include <vector>

#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "vrp/model/domain.hpp"
#include "vrp/model/schedule.hpp"
#include "vrp/score/calculation/score_calculator.hpp"

namespace vrp {

// ---------------------------------------------------------------------------
// Plugin-style constraint components
// ---------------------------------------------------------------------------
// The four core vehicle-routing constraints plus the optional route policies,
// one small component each on the engine's DecomposedObjective. Every solve
// scores on such an assembly: Solver::solve(plan) on the default one
// (vrp/constraints.hpp), the other overloads on the caller's.
// ScoreCalculator::score stays only as a reference full recompute of the four
// core constraints and vehicleMaxEndTimeCost, for the tests and the demo.
//
// Unit choice: with the sequence shape the calculator's unit is one list,
// i.e. one vehicle; members are its visits IN ROUTE ORDER. Every rule but one
// is a per-route sum and runs as a UnitConstraint over the vehicles
// (detail::PerVehicleConstraint: the pool list is no vehicle, so it is not
// one of their units). Only unassignedVisitsCost counts the visits in NO
// route at all, which belongs to no unit, so it runs as a GlobalConstraint.
//
// A component never reads the Visit derived fields (vehicleIndex,
// arrivalTime): walkRoute below re-derives the arrival chain from the unit's
// own member order, which is what makes each cost a pure function of
// (solution, unit, members) as the engine's contract requires. The sequence path
// re-costs a touched route whole, so no delta contract is needed. The four
// core components and vehicleMaxEndTimeCost also answer the engine's move
// previews in O(pieces) from shared per-route prefix sums and time-window
// segments (route_sums.hpp, vrp/model/time_segments.hpp); the other optional
// policies answer 0 for a vehicle without their limit; maxStopsCost,
// maxTravelTimeCost, maxRouteDurationCost, routeDurationCost and
// vehicleFixedCost are route measures (RouteSumsContext::addMeasure,
// detail::MeasuredUnitConstraint) priced in the same call, and the others are
// previewed by writing the candidate route out and calling cost().
//
// Naming: one header per component, named after its struct
// (MaxTravelTimeCost -> max_travel_time_cost.hpp). The registry name is the
// struct name with a lower-case first letter ("maxTravelTimeCost"); Python
// sees it through python_name() ("max_travel_time_cost"). Helpers that are not
// components live in route_sums.hpp (the shared prefix sums) and
// route_geometry.hpp (the enclosing circle).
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
// Score levels: hard, medium and soft. The medium
// level (unassignedVisitsCost) is folded into the engine's Score by
// the calculator as `soft = medium * kMediumUnit + soft` (kMediumFold in
// domain.hpp), so a medium weight is in medium units: weight 1 = one medium
// unit per penalty minute. The opt-in objectives (enclosingCircleRadiusCost,
// routeDurationCost, latencyCost) default to weight 0.
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/adding-a-cost.md. The default assembly scores bit-for-bit
// like ScoreCalculator::score on a plan without route policies other than
// Vehicle::maxEndTime.

using DecomposedCalculator = optimaru::DecomposedObjective<VehicleRoutePlan>;
using ConstraintAssembly = optimaru::ConstraintAssembly<VehicleRoutePlan>;
using VrpUnitConstraint = optimaru::UnitConstraint<VehicleRoutePlan>;
using VrpGlobalConstraint = optimaru::GlobalConstraint<VehicleRoutePlan>;

namespace detail {

struct RouteMetrics {
    Seconds driving = 0;
    Seconds endTime = 0;
    Seconds latency = 0;
};

// Is this list the virtual unassigned pool rather than a real vehicle? The
// solution traits expose the pool as one extra list after the vehicles, so every
// per-route component has to step over it.
inline bool isPool(const VehicleRoutePlan& plan, int unit) {
    return unit >= static_cast<int>(plan.vehicles.size());
}

// The base of every per-vehicle component: a unit constraint that EVALUATES
// the vehicles and not the pool list (scoped_units() = 0 .. vehicles - 1, set
// at reset). The pool's cost is 0 either way, so no score changes; what the
// scope decides is where the literal offset formula (clip = false) charges
// shape_cost(0 - offset): every vehicle, an idle one included, and never the
// pool, which is no vehicle. constraint_costs() reports the scope as
// "units", so the Python score() charges the same vehicles. A component
// that needs its own on_reset() calls this one first, unless its
// costsNothingOn() reads state that on_reset() sets (an order between visits,
// backhauls, profile visit lists): it sets that state first, then calls this
// one, which builds the scope from it.
//
// A component whose cost is 0 on a vehicle whatever its route (a limit the vehicle does not
// set) says so in costsNothingOn(); the scope then leaves that vehicle out, so no move or
// preview asks the component there. That changes no score while the shaping gives 0 for a raw 0
// (offset 0, or the threshold: clip), which is checked at every reset; with a literal offset
// (clip = false) every vehicle stays in the scope, as the offset formula charges each of them.
// constraint_costs() still reports every vehicle (reported_units(); the ones left out cost 0),
// so a Python score() that re-scores those costs with a literal offset charges each of them.
struct PerVehicleConstraint : VrpUnitConstraint {
    using VrpUnitConstraint::VrpUnitConstraint;

    void on_reset(const VehicleRoutePlan& plan) override {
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
    // Every vehicle while this scope is in use; a subclass with a scope of its own (the vehicles
    // that list a break or a capacity dimension) reports that one.
    const std::vector<int>* reported_units() const override {
        const std::vector<int>* scope = scoped_units();
        return scope == &vehicles_ ? &all_ : scope;
    }

protected:
    // True when the component costs 0 on this vehicle whatever route it drives.
    virtual bool costsNothingOn(const Vehicle& /*vehicle*/) const { return false; }

private:
    std::vector<int> all_;       // every vehicle: the scope constraint_costs() reports
    std::vector<int> vehicles_;  // the vehicles evaluated
};

// The arrival / departure chain of one route, re-derived from its member
// order by walkSchedule (vrp/model/schedule.hpp: time windows and breaks).
// Calls onVisit(visitIndex, arrival) in order and returns the driving time of
// the whole route, start depot -> visits... and on to the end depot when the
// route has one (0 for an empty route).
template <typename F>
inline Seconds walkRoute(const VehicleRoutePlan& plan, int vehicleIndex,
                         const std::vector<int>& members, F&& onVisit) {
    return walkSchedule(plan, vehicleIndex, members, onVisit, [](int, Seconds, int) {}).driving;
}

// The driving meters of the route, start depot -> visits... and on to the
// end depot when the route has one (0 for an empty route).
inline Meters routeMeters(const VehicleRoutePlan& plan, int vehicleIndex,
                          const std::vector<int>& members) {
    if (members.empty()) return 0;
    const Vehicle& vehicle = plan.vehicles[vehicleIndex];
    const Matrix& meters = plan.distancesOf(vehicle);
    int previousLocation = vehicle.startLocationIndex;
    Meters total = 0;
    for (int visitIndex : members) {
        const int location = plan.visits[visitIndex].locationIndex;
        total += meters[previousLocation][location];
        previousLocation = location;
    }
    return total + vehicle.endLeg(meters, previousLocation);
}

// Driving, end time and latency of one route. An open route ends at its last
// visit's departure (and the breaks it takes after it); a closed one after the
// drive to its end depot.
inline RouteMetrics routeMetrics(const VehicleRoutePlan& plan, int vehicleIndex,
                                 const std::vector<int>& members) {
    const Seconds departure = plan.vehicles[vehicleIndex].departureTime;
    Seconds latency = 0;
    const RouteSchedule schedule = walkSchedule(
            plan, vehicleIndex, members,
            [&](int, Seconds arrival) { latency += std::max<Seconds>(0, arrival - departure); },
            [](int, Seconds, int) {});
    return RouteMetrics{schedule.driving, schedule.end, latency};
}

// The most a route carries at any one point, in one load dimension, when
// loads may be picked up on the route (Visit::pickupVisitIndex), collected
// by backhaul visits (Visit::backhaul) or the route holds reload stops
// (Visit::reload). The vehicle leaves the depot with the load of every visit
// before its first reload stop that is neither picked up on the route nor a
// backhaul; at each visit it drops that visit's own load, then takes on the
// loads picked up there; a backhaul visit instead takes its own load on,
// which rides to the end of the trip; at each reload stop it unloads what
// the backhauls collected and takes on the depot loads of the visits up to
// the next one. A visit whose pickup visit is not earlier on
// the same route (a group split apart or out of order, which visitGroupCost
// and visitOrderCost price) counts as loaded at the depot. Without pickups and
// reload stops the peak is the summed demand (with demands of 0 or more), the
// rule of a plan that has none. The scratch is reused between calls, as in
// VisitOrderCost: one calculator is used by one thread.
class PeakLoad {
public:
    void reset(const VehicleRoutePlan& plan) {
        position_.assign(plan.visits.size(), 0);
        stamp_.assign(plan.visits.size(), 0);
        epoch_ = 0;
    }

    // The peak of the load `demandOf(visit)` on the route `members`.
    template <typename F>
    std::int64_t operator()(const VehicleRoutePlan& plan, const std::vector<int>& members,
                            F&& demandOf) const {
        ++epoch_;
        for (std::size_t i = 0; i < members.size(); ++i) {
            const auto visit = static_cast<std::size_t>(members[i]);
            position_[visit] = static_cast<int>(i);
            stamp_[visit] = epoch_;
        }
        pickedUp_.assign(members.size(), 0);
        tripLoad_.assign(1, 0);  // the depot load of each trip
        for (std::size_t i = 0; i < members.size(); ++i) {
            const Visit& visit = plan.visits[static_cast<std::size_t>(members[i])];
            if (visit.reload) {
                tripLoad_.push_back(0);
                continue;
            }
            if (visit.backhaul) continue;  // collected on the way, not loaded at the depot
            const std::int64_t quantity = demandOf(visit);
            const int pickup = visit.pickupVisitIndex;
            if (pickup >= 0 && stamp_[static_cast<std::size_t>(pickup)] == epoch_ &&
                position_[static_cast<std::size_t>(pickup)] < static_cast<int>(i)) {
                pickedUp_[static_cast<std::size_t>(position_[static_cast<std::size_t>(pickup)])] +=
                        quantity;
            } else {
                tripLoad_.back() += quantity;  // on board from the depot
            }
        }
        std::int64_t load = tripLoad_.front();
        std::int64_t peak = load;
        std::int64_t collected = 0;  // backhaul loads on board in this trip
        std::size_t trip = 0;
        for (std::size_t i = 0; i < members.size(); ++i) {
            const Visit& visit = plan.visits[static_cast<std::size_t>(members[i])];
            if (visit.reload) {
                load += tripLoad_[++trip] - collected;
                collected = 0;
            } else if (visit.backhaul) {
                const std::int64_t quantity = demandOf(visit);
                load += pickedUp_[i] + quantity;
                collected += quantity;
            } else {
                load += pickedUp_[i] - demandOf(visit);
            }
            peak = std::max(peak, load);
        }
        return peak;
    }

private:
    mutable std::vector<int> position_;
    mutable std::vector<std::uint64_t> stamp_;
    mutable std::vector<std::int64_t> pickedUp_;
    mutable std::vector<std::int64_t> tripLoad_;
    mutable std::uint64_t epoch_ = 0;
};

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

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_COMMON_HPP
