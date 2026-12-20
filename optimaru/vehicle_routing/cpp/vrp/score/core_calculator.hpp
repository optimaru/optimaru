#ifndef VRP_SCORE_CORE_CALCULATOR_HPP
#define VRP_SCORE_CORE_CALCULATOR_HPP

#include <algorithm>
#include <cstdint>
#include <limits>
#include <vector>

#include "optimaru/score/summed_sequence_objective.hpp"
#include "vrp/constraints/max_end_time_cost.hpp"
#include "vrp/constraints/travel_time_cost.hpp"
#include "vrp/constraints/unassigned_visits_cost.hpp"
#include "vrp/constraints/vehicle_capacity_cost.hpp"
#include "vrp/constraints/vehicle_max_end_time_cost.hpp"
#include "vrp/model/domain.hpp"
#include "vrp/model/time_segments.hpp"

namespace vrp {

// ---------------------------------------------------------------------------
// CoreCalculator
// ---------------------------------------------------------------------------
// The search's calculator for an assembly that holds the core five at their
// defaults and nothing else that costs anything on the plan (fuse() picks it,
// fused_calculator.hpp): the four core constraints and the vehicle's own
// deadline, as terms of the engine's SummedSequenceObjective
// (optimaru/score/summed_sequence_objective.hpp).
//
//   hard   vehicleCapacityCost    CapacityTerm    a sum: the demand
//   hard   maxEndTimeCost         ScheduleTerm    whole minutes, from the walk
//   hard   vehicleMaxEndTimeCost  ScheduleTerm    seconds past Vehicle::maxEndTime
//   medium unassignedVisitsCost   UnassignedTerm  a sum: the pool's penalties
//   soft   travelTimeCost         TravelTimeTerm  a sum: the legs
//
// each at its component's kDefaultWeight and kDefaultLevel (vrp/constraints/*.hpp). The
// full-recompute reference is ScoreCalculator::score, checked in the tests
// and under ScoreChecks::Full. A constraint of its own goes into the
// fused calculator (fused_calculator.hpp), not here.
//
// The calculator reads the route lists directly and never the derived fields
// (vehicleIndex / arrivalTime), so it stays right while the engine edits
// lists mid-move; ScoreCalculator refreshes those afterwards.

// The lists are the vehicles' routes, then the pool of unassigned visits.
struct RouteLegs {
    using Solution = VehicleRoutePlan;
    // One leg: the matrix of the list's profile and two locations; from < 0: no leg.
    struct Junction {
        const Matrix* durations;
        int from;
        int to;
    };
    // Every term reads only fields that lists_alike (domain.hpp) compares.
    static constexpr bool kAlikeListsScoreAlike = true;

    static bool isPool(const VehicleRoutePlan& plan, int list) {
        return list >= static_cast<int>(plan.vehicles.size());
    }
    static int list_count(const VehicleRoutePlan& plan) {
        return static_cast<int>(plan.vehicles.size()) + 1;
    }
    static const std::vector<int>& elements(const VehicleRoutePlan& plan, int list) {
        return isPool(plan, list) ? plan.unassignedVisitIndices
                                  : plan.vehicles[static_cast<std::size_t>(list)].visitIndices;
    }
    // The profile a list's legs are in: its vehicle's, the first for the pool.
    static int profile(const VehicleRoutePlan& plan, int list) {
        return isPool(plan, list) ? 0 : plan.vehicles[static_cast<std::size_t>(list)].profileIndex;
    }
    // What every leg of one list reads: its matrix and depots (none for the pool).
    struct Route {
        const Matrix* durations;
        int profile;
        int start;  // -1: no start leg (the pool)
        int end;    // -1: no closing leg (the pool, an open route)
        Seconds departure;
    };
    static Route route(const VehicleRoutePlan& plan, int list) {
        const int p = profile(plan, list);
        const Matrix* m = &plan.durationMatrices[static_cast<std::size_t>(p)];
        if (isPool(plan, list)) return {m, p, -1, -1, 0};
        const Vehicle& vehicle = plan.vehicles[static_cast<std::size_t>(list)];
        return {m, p, vehicle.startLocationIndex,
                vehicle.returnsToDepot() ? vehicle.endLocationIndex : -1, vehicle.departureTime};
    }
    static Junction junction(const VehicleRoutePlan& plan, const Route& route, int from, int to) {
        auto location = [&](int visit) {
            return plan.visits[static_cast<std::size_t>(visit)].locationIndex;
        };
        if (from < 0)
            return {route.durations, to < 0 ? -1 : route.start, to < 0 ? -1 : location(to)};
        if (to < 0) return {route.durations, route.end < 0 ? -1 : location(from), route.end};
        return {route.durations, location(from), location(to)};
    }
    static bool legs_fit(const VehicleRoutePlan& plan, const Route& route, int source) {
        return plan.durationMatrices.size() == 1 || route.profile == profile(plan, source);
    }
    static optimaru::Score score(std::int64_t hard, double medium, double soft) {
        return kMediumFold.to_engine(-hard, -medium, -soft);
    }
    // The seconds a leg drives; 0 for no leg.
    static Seconds drive(const Junction& j) {
        if (j.from < 0) return 0;
        return (*j.durations)[static_cast<std::size_t>(j.from)][static_cast<std::size_t>(j.to)];
    }
};

// A core component's default weight, as the integer the calculator sums with.
template <typename Component>
constexpr std::int64_t coreWeight() {
    static_assert(Component::kDefaultWeight ==
                          static_cast<double>(static_cast<std::int64_t>(Component::kDefaultWeight)),
                  "the core calculator sums in integers: a core weight must be whole");
    return static_cast<std::int64_t>(Component::kDefaultWeight);
}

// vehicleCapacityCost: max(0, demand - capacity) per vehicle.
struct CapacityTerm {
    using Sum = std::int64_t;
    static constexpr bool kElements = true;
    static constexpr bool kLegs = false;
    optimaru::Level level = VehicleCapacityCost::kDefaultLevel;
    std::int64_t weight = coreWeight<VehicleCapacityCost>();
    Sum element(const VehicleRoutePlan& plan, int visit) const {
        return plan.visits[static_cast<std::size_t>(visit)].demand;
    }
    std::int64_t cost(const VehicleRoutePlan& plan, int list, Sum demand) const {
        if (RouteLegs::isPool(plan, list)) return 0;
        return std::max<std::int64_t>(
                0, demand - plan.vehicles[static_cast<std::size_t>(list)].capacity);
    }
};

// travelTimeCost: the seconds a vehicle drives, start -> visits (-> end depot).
struct TravelTimeTerm {
    using Sum = std::int64_t;
    static constexpr bool kElements = false;
    static constexpr bool kLegs = true;
    optimaru::Level level = TravelTimeCost::kDefaultLevel;
    std::int64_t weight = coreWeight<TravelTimeCost>();
    Sum leg(const VehicleRoutePlan&, const RouteLegs::Junction& j) const {
        return RouteLegs::drive(j);
    }
    std::int64_t cost(const VehicleRoutePlan& plan, int list, Sum driving) const {
        return RouteLegs::isPool(plan, list) ? 0 : driving;
    }
};

// unassignedVisitsCost: the penalties of the visits in the pool.
struct UnassignedTerm {
    using Sum = std::int64_t;
    static constexpr bool kElements = true;
    static constexpr bool kLegs = false;
    optimaru::Level level = UnassignedVisitsCost::kDefaultLevel;
    std::int64_t weight = coreWeight<UnassignedVisitsCost>();
    Sum element(const VehicleRoutePlan& plan, int visit) const {
        return plan.visits[static_cast<std::size_t>(visit)].unassignedPenalty();
    }
    std::int64_t cost(const VehicleRoutePlan& plan, int list, Sum penalty) const {
        return RouteLegs::isPool(plan, list) ? penalty : 0;
    }
};

// maxEndTimeCost (the late minutes of the visits) and vehicleMaxEndTimeCost
// (the seconds the route ends past Vehicle::maxEndTime), both read off the
// route's time-window segment (time_segments.hpp). The late minutes are
// counted by a walk only when the segment says some visit is late. A visit's
// one window is read off minStartTime / maxEndTime, as the schedule walk
// does on a plan with no visit of several windows and no break: the only
// plans fuse() (fused_calculator.cpp) hands to the fused terms.
struct ScheduleTerm {
    using Seg = TimeSegment;
    using State = Seconds;  // the arrival at a visit
    using Leg = Seconds;
    std::int64_t lateWeight = coreWeight<MaxEndTimeCost>();
    std::int64_t vehicleLateWeight = coreWeight<VehicleMaxEndTimeCost>();
    optimaru::Level lateLevel = MaxEndTimeCost::kDefaultLevel;
    optimaru::Level vehicleLateLevel = VehicleMaxEndTimeCost::kDefaultLevel;

    Leg leg(const VehicleRoutePlan&, const RouteLegs::Junction& j) const {
        return RouteLegs::drive(j);
    }
    Seg element(const VehicleRoutePlan& plan, int visit) const {
        return TimeSegment::of(plan.visits[static_cast<std::size_t>(visit)]);
    }
    Seg join(const VehicleRoutePlan&, const Seg& a, Leg leg, const Seg& b) const {
        return TimeSegment::join(a, leg, b);
    }
    // A route being put together: when it leaves its last visit so far, and
    // whether a visit on it is late.
    struct Acc {
        Seconds departure = 0;
        bool late = false;
    };
    Acc start(const VehicleRoutePlan&, const RouteLegs::Route& route) const {
        return {route.departure, false};
    }
    State enter(const VehicleRoutePlan&, const Acc& acc, Leg leg) const {
        return acc.departure + leg;
    }
    bool free(const VehicleRoutePlan&, const Seg& run, State entry) const {
        return run.onTime(entry);
    }
    Acc pass(const VehicleRoutePlan&, const Acc& acc, State entry, const Seg& run,
             bool free) const {
        return {run.departure(entry), acc.late || !free};
    }
    Acc close(const VehicleRoutePlan&, const Acc& acc, Leg leg) const {
        return {acc.departure + leg, acc.late};
    }
    State next(const VehicleRoutePlan& plan, State at, int from, Leg leg, int) const {
        const Visit& visit = plan.visits[static_cast<std::size_t>(from)];
        return std::max(at, visit.minStartTime) + visit.serviceDuration + leg;
    }
    std::int64_t charge(const VehicleRoutePlan& plan, State at, int visit) const {
        return lateMinutesAt(plan.visits[static_cast<std::size_t>(visit)], at);
    }
    // Whether some visit can be late or some vehicle has a deadline. A visit
    // is reached at the latest after the latest departure or opening, n legs
    // at their longest and the other visits' service, so a visit whose
    // service ends by then at the latest is never late. On a plan whose
    // deadlines never bind (the capacitated benchmarks) the term is skipped.
    bool active(const VehicleRoutePlan& plan) const {
        for (const Vehicle& vehicle : plan.vehicles)
            if (vehicle.maxEndTime > 0) return true;
        Seconds longest = 0;
        for (const Matrix& m : plan.durationMatrices)
            for (const auto& row : m)
                for (Seconds leg : row) longest = std::max(longest, leg);
        Seconds start = 0, service = 0;
        for (const Vehicle& vehicle : plan.vehicles) start = std::max(start, vehicle.departureTime);
        for (const Visit& visit : plan.visits) {
            start = std::max(start, visit.minStartTime);
            service += visit.serviceDuration;
        }
        // A bound past the range of Seconds (a sentinel leg for an unreachable
        // pair) proves nothing: keep the term.
        const auto visits = static_cast<Seconds>(plan.visits.size());
        const Seconds room = std::numeric_limits<Seconds>::max() - start - service;
        if (visits > 0 && longest > room / visits) return true;
        const Seconds latest = start + longest * visits + service;
        for (const Visit& visit : plan.visits)
            if (visit.maxEndTime < latest) return true;
        return false;
    }
    template <typename Exact, typename Emit>
    void costs(const VehicleRoutePlan& plan, int list, const Acc& whole, Exact&& exact,
               Emit&& emit) const {
        if (RouteLegs::isPool(plan, list)) return;
        if (whole.late) emit(lateLevel, lateWeight * exact());
        const Seconds limit = plan.vehicles[static_cast<std::size_t>(list)].maxEndTime;
        // whole.departure: when the route ends (its departure when idle).
        if (limit > 0 && whole.departure > limit)
            emit(vehicleLateLevel, vehicleLateWeight * (whole.departure - limit));
    }
};

using CoreCalculator = optimaru::SummedSequenceObjective<RouteLegs, CapacityTerm, TravelTimeTerm,
                                                         UnassignedTerm, ScheduleTerm>;

// The hard / medium / soft view of a calculator's current state (CoreCalculator,
// FusedCalculator).
template <typename Calculator>
Score currentScore(const Calculator& calculator) {
    const auto levels = calculator.penalties();
    return Score{-levels.hard, optimaru::round_score_level(-levels.medium, "medium"),
                 optimaru::round_score_level(-levels.soft, "soft")};
}

}  // namespace vrp

#endif  // VRP_SCORE_CORE_CALCULATOR_HPP
