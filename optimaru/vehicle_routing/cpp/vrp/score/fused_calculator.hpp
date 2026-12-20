#ifndef VRP_SCORE_FUSED_CALCULATOR_HPP
#define VRP_SCORE_FUSED_CALCULATOR_HPP

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

#include "optimaru/score/summed_sequence_objective.hpp"
#include "vrp/constraints/common.hpp"
#include "vrp/model/domain.hpp"
#include "vrp/model/time_segments.hpp"
#include "vrp/score/core_calculator.hpp"

namespace vrp {

// ---------------------------------------------------------------------------
// FusedCalculator
// ---------------------------------------------------------------------------
// A constraint assembly scored as terms of the engine's SummedSequenceObjective,
// with the knobs of each instance (weight, level, exponent, offset, clip) as
// the assembly states them. Solver::solve(plan, calculator) searches with it
// when every constraint of the calculator that can cost anything is one of
// these terms (fuse() below), and scores the result with the assembly.
//
//   LoadTerm      the demand, visits and stops of a route: vehicleCapacityCost,
//                 minCapacityUtilizationCost, maxStopsCost, vehicleFixedCost
//   DriveTerm     its driving seconds: travelTimeCost, maxTravelTimeCost
//   DistanceTerm  its driving meters: travelDistanceCost
//   DimensionsTerm  its demand per extra capacity dimension: vehicleCapacitiesCost
//   PoolTerm      the penalties of the unassigned visits: unassignedVisitsCost
//   TimesTerm     its time-window segments: maxEndTimeCost, vehicleMaxEndTimeCost
//
// Each raw cost is the one its component computes (vrp/constraints/*.hpp) on a
// plan without breaks, several windows on a visit, or loads picked up on the
// route (the plans fuse() accepts), emitted for the units the component
// evaluates: every vehicle, and only the vehicles that list capacities for
// vehicleCapacitiesCost; the pool for unassignedVisitsCost.

// The lists of FusedCalculator: RouteLegs, with the distance matrix on every leg.
struct FusedLegs : RouteLegs {
    struct Junction {
        const Matrix* durations;
        const Matrix* meters;
        int from;  // < 0: no leg
        int to;
    };
    struct Route {
        const Matrix* durations;
        const Matrix* meters;
        int profile;
        int start;
        int end;
        Seconds departure;
    };
    static Route route(const VehicleRoutePlan& plan, int list) {
        const RouteLegs::Route r = RouteLegs::route(plan, list);
        return {r.durations, &plan.distanceMatrices[static_cast<std::size_t>(r.profile)],
                r.profile,   r.start,
                r.end,       r.departure};
    }
    static Junction junction(const VehicleRoutePlan& plan, const Route& route, int from, int to) {
        const RouteLegs::Junction j = RouteLegs::junction(
                plan, {route.durations, route.profile, route.start, route.end, route.departure},
                from, to);
        return {j.durations, route.meters, j.from, j.to};
    }
    static bool legs_fit(const VehicleRoutePlan& plan, const Route& route, int source) {
        return plan.durationMatrices.size() == 1 || route.profile == profile(plan, source);
    }
    static Seconds drive(const Junction& j) {
        if (j.from < 0) return 0;
        return (*j.durations)[static_cast<std::size_t>(j.from)][static_cast<std::size_t>(j.to)];
    }
    static Meters meters(const Junction& j) {
        if (j.from < 0) return 0;
        return (*j.meters)[static_cast<std::size_t>(j.from)][static_cast<std::size_t>(j.to)];
    }
};

namespace fused {

// The seconds of a leg of either domain (RouteLegs, FusedLegs); 0 for no leg.
template <typename Junction>
Seconds drive(const Junction& j) {
    if (j.from < 0) return 0;
    return (*j.durations)[static_cast<std::size_t>(j.from)][static_cast<std::size_t>(j.to)];
}

// What a route holds, added up: demand, visits, and the visits that are no
// reload stop.
struct Load {
    std::int64_t demand = 0;
    std::int64_t visits = 0;
    std::int64_t stops = 0;
    Load operator+(const Load& o) const {
        return {demand + o.demand, visits + o.visits, stops + o.stops};
    }
    Load operator-(const Load& o) const {
        return {demand - o.demand, visits - o.visits, stops - o.stops};
    }
};

// The demand per extra capacity dimension, up to kMaxDimensions: fuse()
// refuses a plan with more, so DimensionsTerm may drop the rest.
constexpr std::size_t kMaxDimensions = 4;
struct Dimensions {
    std::array<std::int64_t, kMaxDimensions> load{};
    Dimensions operator+(const Dimensions& o) const {
        Dimensions out;
        for (std::size_t d = 0; d < kMaxDimensions; ++d) out.load[d] = load[d] + o.load[d];
        return out;
    }
    Dimensions operator-(const Dimensions& o) const {
        Dimensions out;
        for (std::size_t d = 0; d < kMaxDimensions; ++d) out.load[d] = load[d] - o.load[d];
        return out;
    }
};

}  // namespace fused

struct LoadTerm {
    static constexpr int kSlots = 4;
    enum Slot { kCapacity, kMinUtilization, kMaxStops, kFixed };
    std::vector<optimaru::TermInstance> instances[kSlots];

    using Sum = fused::Load;
    static constexpr bool kElements = true;
    static constexpr bool kLegs = false;
    Sum element(const VehicleRoutePlan& plan, int visit) const {
        const Visit& v = plan.visits[static_cast<std::size_t>(visit)];
        return {v.demand, 1, v.reload ? 0 : 1};
    }
    template <typename Emit>
    [[gnu::always_inline]] void costs(const VehicleRoutePlan& plan, int list, const Sum& load,
                                      Emit&& emit) const {
        if (RouteLegs::isPool(plan, list)) return;
        const Vehicle& vehicle = plan.vehicles[static_cast<std::size_t>(list)];
        if (!instances[kCapacity].empty())
            emit(kCapacity, std::max<std::int64_t>(0, load.demand - vehicle.capacity));
        if (!instances[kMinUtilization].empty())
            emit(kMinUtilization,
                 load.visits == 0 || vehicle.minLoadRatio <= 0
                         ? 0.0
                         : std::max(0.0, vehicle.capacity * vehicle.minLoadRatio -
                                                 static_cast<double>(load.demand)));
        if (!instances[kMaxStops].empty())
            emit(kMaxStops, vehicle.maxStops <= 0
                                    ? std::int64_t{0}
                                    : std::max<std::int64_t>(0, load.stops - vehicle.maxStops));
        if (!instances[kFixed].empty()) emit(kFixed, load.visits == 0 ? 0.0 : vehicle.fixedCost);
    }
};

struct DriveTerm {
    static constexpr int kSlots = 2;
    enum Slot { kTravelTime, kMaxTravelTime };
    std::vector<optimaru::TermInstance> instances[kSlots];

    using Sum = std::int64_t;
    static constexpr bool kElements = false;
    static constexpr bool kLegs = true;
    template <typename Junction>
    Sum leg(const VehicleRoutePlan&, const Junction& j) const {
        return fused::drive(j);
    }
    template <typename Emit>
    [[gnu::always_inline]] void costs(const VehicleRoutePlan& plan, int list, Sum driving,
                                      Emit&& emit) const {
        if (RouteLegs::isPool(plan, list)) return;
        const Seconds limit = plan.vehicles[static_cast<std::size_t>(list)].maxTravelTime;
        if (!instances[kTravelTime].empty()) emit(kTravelTime, driving);
        if (!instances[kMaxTravelTime].empty())
            emit(kMaxTravelTime, limit <= 0 ? Seconds{0} : std::max<Seconds>(0, driving - limit));
    }
};

struct DistanceTerm {
    static constexpr int kSlots = 1;
    std::vector<optimaru::TermInstance> instances[kSlots];

    using Sum = std::int64_t;
    static constexpr bool kElements = false;
    static constexpr bool kLegs = true;
    Sum leg(const VehicleRoutePlan&, const FusedLegs::Junction& j) const {
        return FusedLegs::meters(j);
    }
    template <typename Emit>
    [[gnu::always_inline]] void costs(const VehicleRoutePlan& plan, int list, Sum meters,
                                      Emit&& emit) const {
        if (RouteLegs::isPool(plan, list)) return;
        emit(0, static_cast<double>(meters) *
                        plan.vehicles[static_cast<std::size_t>(list)].unitDistanceCost);
    }
};

struct DimensionsTerm {
    static constexpr int kSlots = 1;
    std::vector<optimaru::TermInstance> instances[kSlots];

    // A plan whose vehicles list no capacity dimension has no unit to charge.
    bool active(const VehicleRoutePlan& plan) const { return plan.hasCapacityDimensions(); }

    using Sum = fused::Dimensions;
    static constexpr bool kElements = true;
    static constexpr bool kLegs = false;
    Sum element(const VehicleRoutePlan& plan, int visit) const {
        const std::vector<int>& demands = plan.visits[static_cast<std::size_t>(visit)].demands;
        Sum out;
        for (std::size_t d = 0; d < demands.size() && d < fused::kMaxDimensions; ++d)
            out.load[d] = demands[d];
        return out;
    }
    template <typename Emit>
    [[gnu::always_inline]] void costs(const VehicleRoutePlan& plan, int list, const Sum& load,
                                      Emit&& emit) const {
        if (RouteLegs::isPool(plan, list)) return;
        const std::vector<int>& capacities =
                plan.vehicles[static_cast<std::size_t>(list)].capacities;
        if (capacities.empty()) return;  // not one of the component's units
        std::int64_t over = 0;
        for (std::size_t d = 0; d < capacities.size(); ++d)
            over += std::max<std::int64_t>(0, load.load[d] - capacities[d]);
        emit(0, over);
    }
};

struct PoolTerm {
    static constexpr int kSlots = 1;
    std::vector<optimaru::TermInstance> instances[kSlots];

    using Sum = std::int64_t;
    static constexpr bool kElements = true;
    static constexpr bool kLegs = false;
    Sum element(const VehicleRoutePlan& plan, int visit) const {
        return plan.visits[static_cast<std::size_t>(visit)].unassignedPenalty();
    }
    template <typename Emit>
    [[gnu::always_inline]] void costs(const VehicleRoutePlan& plan, int list, Sum penalty,
                                      Emit&& emit) const {
        if (RouteLegs::isPool(plan, list)) emit(0, penalty);
    }
};

// ScheduleTerm's segments and walk, with the knobs of maxEndTimeCost and
// vehicleMaxEndTimeCost.
struct TimesTerm : ScheduleTerm {
    static constexpr int kSlots = 4;
    enum Slot { kLate, kVehicleLate, kMaxRouteDuration, kRouteDuration };
    std::vector<optimaru::TermInstance> instances[kSlots];

    // The deadlines only where one can be missed (ScheduleTerm::active); the
    // route's duration always.
    bool active(const VehicleRoutePlan& plan) const {
        return !instances[kMaxRouteDuration].empty() || !instances[kRouteDuration].empty() ||
               ScheduleTerm::active(plan);
    }

    template <typename Junction>
    Leg leg(const VehicleRoutePlan&, const Junction& j) const {
        return fused::drive(j);
    }
    template <typename Route>
    Acc start(const VehicleRoutePlan&, const Route& route) const {
        return {route.departure, false};
    }
    template <typename Exact, typename Emit>
    [[gnu::always_inline]] void costs(const VehicleRoutePlan& plan, int list, const Acc& whole,
                                      Exact&& exact, Emit&& emit) const {
        if (RouteLegs::isPool(plan, list)) return;
        if (!instances[kLate].empty())
            emit(kLate, whole.late ? std::int64_t{exact()} : std::int64_t{0});
        const Vehicle& vehicle = plan.vehicles[static_cast<std::size_t>(list)];
        const Seconds limit = vehicle.maxEndTime;
        if (!instances[kVehicleLate].empty())
            emit(kVehicleLate,
                 limit > 0 && whole.departure > limit ? whole.departure - limit : Seconds{0});
        // whole.departure: when the route ends, its departure when idle.
        const Seconds duration = whole.departure - vehicle.departureTime;
        if (!instances[kMaxRouteDuration].empty())
            emit(kMaxRouteDuration,
                 vehicle.maxRouteDuration <= 0
                         ? Seconds{0}
                         : std::max<Seconds>(0, duration - vehicle.maxRouteDuration));
        if (!instances[kRouteDuration].empty()) emit(kRouteDuration, duration);
    }
};

// latencyCost: the arrivals at the visits, less the departure. A run's summary
// is its time-window segment and, for an entry late enough that nothing on it
// waits, its arrivals as a line in the entry time: an arrival at its first
// visit at t arrives at its i-th at t + D_i. Entered earlier, it is walked.
struct LatencyTerm {
    static constexpr int kSlots = 1;
    std::vector<optimaru::TermInstance> instances[kSlots];

    struct Seg {
        TimeSegment times;
        std::int64_t visits = 0;
        Seconds offsets = 0;  // the sum of D_i
        // The earliest entry at which no visit of the run waits.
        Seconds steady = std::numeric_limits<Seconds>::min() / 4;
    };
    using State = Seconds;  // the arrival at a visit
    using Leg = Seconds;
    struct Acc {
        Seconds departure = 0;
        std::int64_t visits = 0;
    };

    Leg leg(const VehicleRoutePlan&, const FusedLegs::Junction& j) const {
        return FusedLegs::drive(j);
    }
    Seg element(const VehicleRoutePlan& plan, int visit) const {
        const Visit& v = plan.visits[static_cast<std::size_t>(visit)];
        return {TimeSegment::of(v), 1, 0, v.minStartTime};
    }
    Seg join(const VehicleRoutePlan&, const Seg& a, Leg leg, const Seg& b) const {
        const Seconds shift = a.times.duration + leg;
        return {TimeSegment::join(a.times, leg, b.times), a.visits + b.visits,
                a.offsets + b.offsets + b.visits * shift, std::max(a.steady, b.steady - shift)};
    }
    Acc start(const VehicleRoutePlan&, const FusedLegs::Route& route) const {
        return {route.departure, 0};
    }
    State enter(const VehicleRoutePlan&, const Acc& acc, Leg leg) const {
        return acc.departure + leg;
    }
    bool free(const VehicleRoutePlan&, const Seg& run, State) const { return run.visits == 0; }
    bool charged(const VehicleRoutePlan&, const Seg& run, State entry, std::int64_t& out) const {
        if (entry < run.steady) return false;
        out = run.visits * entry + run.offsets;
        return true;
    }
    Acc pass(const VehicleRoutePlan&, const Acc& acc, State entry, const Seg& run, bool) const {
        return {run.times.departure(entry), acc.visits + run.visits};
    }
    Acc close(const VehicleRoutePlan&, const Acc& acc, Leg leg) const {
        return {acc.departure + leg, acc.visits};
    }
    State next(const VehicleRoutePlan& plan, State at, int from, Leg leg, int) const {
        const Visit& visit = plan.visits[static_cast<std::size_t>(from)];
        return std::max(at, visit.minStartTime) + visit.serviceDuration + leg;
    }
    std::int64_t charge(const VehicleRoutePlan&, State at, int) const { return at; }
    template <typename Exact, typename Emit>
    [[gnu::always_inline]] void costs(const VehicleRoutePlan& plan, int list, const Acc& whole,
                                      Exact&& exact, Emit&& emit) const {
        if (RouteLegs::isPool(plan, list)) return;
        if (whole.visits == 0) {
            emit(0, std::int64_t{0});
            return;
        }
        const Seconds departure = plan.vehicles[static_cast<std::size_t>(list)].departureTime;
        // LatencyCost sums max(0, arrival - departure). Every arrival is at
        // or after the vehicle's departure while drive times are not
        // negative (the matrices are validated so), so the clamp never bites
        // and the difference of the sums is exact.
        emit(0, exact() - whole.visits * departure);
    }
};

namespace fused {

// The flags of the two profile visit components (ProfileVisitTable), one row
// per profile visit entry and one for the vehicles that name none, for up to
// kMaxRows rows.
constexpr std::size_t kMaxRows = 5;
struct ProfileFlags {
    std::vector<std::array<std::uint8_t, kMaxRows>> forbidden;  // per visit, per row
    std::vector<std::array<std::uint8_t, kMaxRows>> unmatched;  // per visit, per row
    std::vector<std::size_t> rowOf;                             // per vehicle
};
struct ProfileCounts {
    std::array<std::int64_t, kMaxRows> forbidden{};
    std::array<std::int64_t, kMaxRows> unmatched{};
    ProfileCounts operator+(const ProfileCounts& o) const {
        ProfileCounts out;
        for (std::size_t r = 0; r < kMaxRows; ++r) {
            out.forbidden[r] = forbidden[r] + o.forbidden[r];
            out.unmatched[r] = unmatched[r] + o.unmatched[r];
        }
        return out;
    }
    ProfileCounts operator-(const ProfileCounts& o) const {
        ProfileCounts out;
        for (std::size_t r = 0; r < kMaxRows; ++r) {
            out.forbidden[r] = forbidden[r] - o.forbidden[r];
            out.unmatched[r] = unmatched[r] - o.unmatched[r];
        }
        return out;
    }
};

}  // namespace fused

// profileForbiddenVisitCost and profilePreferredVisitCost: per vehicle, the
// visits of its route that its row flags, counted for every row at once.
struct ProfileTerm {
    static constexpr int kSlots = 2;
    enum Slot { kForbidden, kPreferred };
    std::vector<optimaru::TermInstance> instances[kSlots];
    std::shared_ptr<const fused::ProfileFlags> flags;  // set by fuse()

    using Sum = fused::ProfileCounts;
    static constexpr bool kElements = true;
    static constexpr bool kLegs = false;
    Sum element(const VehicleRoutePlan&, int visit) const {
        Sum out;
        const auto v = static_cast<std::size_t>(visit);
        for (std::size_t r = 0; r < fused::kMaxRows; ++r) {
            out.forbidden[r] = flags->forbidden[v][r];
            out.unmatched[r] = flags->unmatched[v][r];
        }
        return out;
    }
    template <typename Emit>
    [[gnu::always_inline]] void costs(const VehicleRoutePlan& plan, int list, const Sum& counts,
                                      Emit&& emit) const {
        if (RouteLegs::isPool(plan, list)) return;
        const std::size_t row = flags->rowOf[static_cast<std::size_t>(list)];
        if (!instances[kForbidden].empty()) emit(kForbidden, counts.forbidden[row]);
        if (!instances[kPreferred].empty()) emit(kPreferred, counts.unmatched[row]);
    }
};

using FusedCalculator = optimaru::SummedSequenceObjective<FusedLegs, LoadTerm, DriveTerm,
                                                          DistanceTerm, DimensionsTerm, PoolTerm,
                                                          TimesTerm, LatencyTerm, ProfileTerm>;

// vehicleCapacityCost alone: the demand of a route, for LeanCalculator.
struct DemandTerm {
    static constexpr int kSlots = 1;
    std::vector<optimaru::TermInstance> instances[kSlots];

    using Sum = std::int64_t;
    static constexpr bool kElements = true;
    static constexpr bool kLegs = false;
    Sum element(const VehicleRoutePlan& plan, int visit) const {
        return plan.visits[static_cast<std::size_t>(visit)].demand;
    }
    template <typename Emit>
    [[gnu::always_inline]] void costs(const VehicleRoutePlan& plan, int list, Sum demand,
                                      Emit&& emit) const {
        if (RouteLegs::isPool(plan, list)) return;
        emit(0, std::max<std::int64_t>(
                        0, demand - plan.vehicles[static_cast<std::size_t>(list)].capacity));
    }
};

// The terms of an assembly that holds nothing but the core five constraints
// and the route's duration (a plan without vehicle limits but max_end_time
// and max_route_duration): a term the search never turns on costs a little
// in every preview, so it is left out of the type.
using LeanCalculator =
        optimaru::SummedSequenceObjective<RouteLegs, DemandTerm, DriveTerm, PoolTerm, TimesTerm>;

// What fuse() gives: the smallest of three calculators that holds every
// constraint of the assembly, so that no term the search never turns on is
// in the type. CoreCalculator when the assembly holds the core five at their
// defaults and nothing else that costs anything; LeanCalculator when it holds
// those and the route's duration, with any knobs; FusedCalculator otherwise.
class Fused {
public:
    // `deadlines`: some vehicle of the plan has a maxEndTime, which
    // CoreCalculator charges whatever the assembly holds.
    Fused(std::unique_ptr<FusedCalculator> full, bool deadlines);
    // Exactly one of the three is set.
    optimaru::Objective<VehicleRoutePlan>& objective() {
        if (core_) return *core_;
        if (lean_) return *lean_;
        assert(full_);
        return *full_;
    }
    bool core() const { return core_ != nullptr; }
    bool lean() const { return lean_ != nullptr; }
    // The hard / medium / soft view of the calculator's current state.
    Score current() const;

private:
    std::unique_ptr<FusedCalculator> full_;
    std::unique_ptr<LeanCalculator> lean_;
    std::unique_ptr<CoreCalculator> core_;
};

// A calculator that scores like `assembly` on `plan`, or none when some
// constraint of the assembly that can cost anything there is no term of it,
// or the plan has what the terms do not read (breaks, several windows on a
// visit, loads picked up on the route, more than kMaxDimensions capacity
// dimensions or kMaxRows - 1 profile visit entries). `assembly` has been
// reset on `plan` (its scopes are built). A constraint at weight 0, or one
// that evaluates no unit, costs nothing and is left out; so is visitGroupCost
// on a plan without groups.
std::unique_ptr<Fused> fuse(const DecomposedCalculator& assembly, const VehicleRoutePlan& plan);

}  // namespace vrp

#endif  // VRP_SCORE_FUSED_CALCULATOR_HPP
