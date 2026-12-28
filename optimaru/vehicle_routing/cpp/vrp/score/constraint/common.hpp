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

// Bases and helpers of the constraint components. A unit is a vehicle and its members are its
// visits in route order. visitGroupCost and unassignedVisitsCost are globals; all others derive
// from detail::PerVehicleConstraint.
//
// A component must not read the derived fields of a visit (vehicleIndex, arrivalTime): walkRoute
// below computes the arrivals from the member order, so that a cost depends on (solution, unit,
// members) only. A changed route is costed whole, so there is no delta. Move previews are answered
// from shared prefix sums where possible (route_sums.hpp), else by cost() on the written-out
// candidate route.
//
// Docs: docs/adding-a-cost.md and optimaru/score/constraint/constraint_assembly.hpp.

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

// The list after the vehicles, which holds the unassigned visits.
inline bool isPool(const VehicleRoutePlan& plan, int unit) {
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
// A subclass with its own on_reset() calls this one first, unless its costsNothingOn() reads state
// that on_reset() sets: then it sets that state before the call.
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
    // A subclass with a scope of its own (vehicles that list breaks or capacities) reports that
    // one.
    const std::vector<int>* reported_units() const override {
        const std::vector<int>* scope = scoped_units();
        return scope == &vehicles_ ? &all_ : scope;
    }

protected:
    // True when the cost is 0 on this vehicle whatever its route.
    virtual bool costsNothingOn(const Vehicle& /*vehicle*/) const { return false; }

private:
    std::vector<int> all_;       // every vehicle: the scope constraint_costs() reports
    std::vector<int> vehicles_;  // the vehicles evaluated
};

// The arrivals of one route, computed from its member order by walkSchedule
// (vrp/model/schedule.hpp). Calls onVisit(visitIndex, arrival) in order. Returns the driving
// seconds of the route, the leg to the end depot included (0 for an empty route).
template <typename F>
inline Seconds walkRoute(const VehicleRoutePlan& plan, int vehicleIndex,
                         const std::vector<int>& members, F&& onVisit) {
    return walkSchedule(plan, vehicleIndex, members, onVisit, [](int, Seconds, int) {}).driving;
}

// Driving meters of the route, the leg to the end depot included (0 for an empty route).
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

// Driving, end time and latency of one route. An open route ends at the departure from its last
// visit, plus the breaks taken after it.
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

// The most a route carries at any one point, in one load dimension, on a plan with pickups,
// backhauls or reload stops.
//
// The vehicle leaves the depot with the depot loads up to its first reload stop. At a visit it
// drops that visit's load and takes on the loads picked up there. A backhaul's load is taken on and
// rides to the end of the trip. A reload stop unloads the backhauls and takes on the depot loads up
// to the next one. A visit whose pickup is not earlier on the same route counts as loaded at the
// depot. The buffers are reused between calls: one thread per calculator.
class PeakLoad {
public:
    void reset(const VehicleRoutePlan& plan) {
        position_.assign(plan.visits.size(), 0);
        stamp_.assign(plan.visits.size(), 0);
        epoch_ = 0;
    }

    // The peak of `demandOf(visit)` on the route `members`.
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
