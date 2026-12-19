#ifndef VRP_DOMAIN_HPP
#define VRP_DOMAIN_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/hard_medium_soft_score.hpp"
#include "optimaru/score/levels.hpp"

namespace vrp {

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------
// Every timestamp in a single problem falls on the same day ("tomorrow at
// HH:MM"), so time is an int64 number of seconds from a common reference
// (start of that day). All arithmetic (arrival = departure + drivingSeconds,
// etc.) is then plain integer math.
using Seconds = std::int64_t;
using Meters = std::int64_t;

constexpr Seconds NULL_TIME = -1;  // no time (e.g. an unassigned visit)

// A square matrix over the plan's locations, indexed by Location::index:
// driving seconds or driving meters from row to column.
using Matrix = std::vector<std::vector<std::int64_t>>;

// ---------------------------------------------------------------------------
// Score
// ---------------------------------------------------------------------------
// A three-level hard / medium / soft score.
// Constraints *penalize*, so scores are <= 0; higher (closer to zero) is
// better. Comparison is lexicographic: hard dominates medium dominates soft.
//
// The generic engine (core/optimaru/) only knows Score(int64 hard, double
// soft), so the two lower levels are packed into one (the food-packaging
// use case's convention):
//
//   engine.hard = hard
//   engine.soft = medium * kMediumUnit + soft      (kMediumUnit = 10^9)
//
// Every constraint penalizes whole seconds or whole minutes, so medium and
// soft are integers and the combined int64 converts to double exactly while
// |medium * kMediumUnit + soft| < 2^53. That preserves the hard / medium / soft
// lexicographic order as long as
//   |soft|   < 10^9   (total driving seconds == ~31 years of driving), and
//   |medium| < 9*10^6 (service minutes of the unassigned visits == ~17 years),
// which holds with an enormous margin at any instance size this solver is
// used on. Feasibility stays hard-only.
//
// The fold is declared ONCE, here: toEngineScore below packs the monolithic
// Score with it, and the MediumFoldOf<VehicleRoutePlan> specialization at the
// end of this header hands the same constant to the decomposed calculator,
// which keeps a separate medium accumulator. A medium constraint's weight is
// therefore in medium units (unassignedVisitsCost: 1), never 10^9.
constexpr std::int64_t kMediumUnit = 1000000000LL;  // 10^9
constexpr optimaru::MediumFold kMediumFold =
        optimaru::MediumFold::into_soft(static_cast<double>(kMediumUnit));

using Score = optimaru::HardMediumSoftScore;

// On the medium or the soft level of Solver::Config::target_score: no floor on
// the soft side, so only the hard level is compared. stop_at_first_feasible
// passes (0, kNoLevelFloor, kNoLevelFloor).
using optimaru::kNoLevelFloor;

inline optimaru::Score toEngineScore(const Score& s) {
    return optimaru::to_engine_score(kMediumFold, s);
}

// A best-score limit (Solver::Config::target_score) in engine terms.
inline optimaru::Score toEngineScoreLimit(const Score& limit) {
    return optimaru::to_engine_score_limit(kMediumFold, limit);
}

// Inverse of toEngineScore.
inline Score fromEngineScore(const optimaru::Score& e) {
    return optimaru::from_engine_score(kMediumFold, e);
}

// ---------------------------------------------------------------------------
// Location
// ---------------------------------------------------------------------------
// Every distinct point (each depot, each visit) is registered once and
// referenced by index into the matrices of VehicleRoutePlan.
struct Location {
    double latitude = 0.0;
    double longitude = 0.0;
    int index = -1;  // row/column into every matrix
};

// ---------------------------------------------------------------------------
// TimeWindow, Break
// ---------------------------------------------------------------------------
// One window a visit may be served in: service may start at `start` at the
// earliest, and arrival + service duration should be at `end` at the latest
// (the visit deadline is measured from the arrival, see maxEndTimeCost).
struct TimeWindow {
    Seconds start = 0;
    Seconds end = 0;
};

// A rest a vehicle's driver takes: it starts between earliestStart and
// latestStart and lasts `duration` seconds (see Vehicle::breaks).
struct Break {
    Seconds earliestStart = 0;
    Seconds latestStart = 0;
    Seconds duration = 0;
};

// ---------------------------------------------------------------------------
// Visit  (the list element)
// ---------------------------------------------------------------------------
// The input fields are immutable; the derived fields (vehicleIndex,
// arrivalTime) are recomputed from the vehicle routes.
struct Visit {
    std::string id;
    std::string name;
    int locationIndex = -1;
    int demand = 0;
    Seconds minStartTime = 0;
    Seconds maxEndTime = 0;
    Seconds serviceDuration = 0;  // seconds

    // Medium-level cost of leaving this visit unrouted.
    //
    // By default (kUnassignedPenaltyAuto) an unassigned visit is penalized
    // on the medium level by its service duration in minutes. That rule is degenerate whenever
    // service durations are small or zero — the penalty rounds to 0, "route
    // nothing" scores 0hard/0medium/0soft, and dropping every visit becomes
    // the optimum. Real instances (which typically carry an
    // explicit per-visit unassigned_penalty) need to say what a dropped visit
    // actually costs, so this field lets them.
    static constexpr Seconds kUnassignedPenaltyAuto = -1;
    std::int64_t unassignedPenaltyMinutes = kUnassignedPenaltyAuto;

    // The medium penalty actually charged when this visit is unrouted. A
    // reload stop (below) left off every route costs nothing by default: it is
    // an offer of one more trip, not a job.
    std::int64_t unassignedPenalty() const {
        if (unassignedPenaltyMinutes != kUnassignedPenaltyAuto) return unassignedPenaltyMinutes;
        return reload ? 0 : serviceDuration / 60;
    }

    // The group this visit travels in, or -1 for none. The visits of one
    // group ride one vehicle together, or all wait (visitGroupCost): several
    // orders the input has merged into one job.
    int groupIndex = -1;
    // The visits of its group this one comes after on the route
    // (visitOrderCost). Together they are a partial order on the group: a
    // visit named by none and naming none may go anywhere among the others.
    std::vector<int> afterVisitIndices = {};
    // The visit of its group where this visit's load (demand and demands) is
    // picked up, or -1 (the default) when it is loaded at the depot. The load
    // rides from that visit to this one: the vehicle carries it only between
    // the two, so the capacity costs hold the most a route carries at any one
    // point (VehicleRoutePlan::hasPickups) instead of its summed demand. The
    // pickup visit is one of afterVisitIndices (checkVisitGroups), so
    // visitOrderCost keeps it first.
    int pickupVisitIndex = -1;
    // A reload stop: the vehicle unloads what it carries from the depot and
    // takes on the depot loads of the visits up to its next reload stop (or
    // the end of the route), so a route is one trip more per reload stop it
    // holds. The vehicle leaves its start depot with the depot loads of the
    // visits before its first reload stop; loads picked up on the route
    // (pickupVisitIndex) ride on as before. The capacity costs then hold the
    // most a route carries at any one point, i.e. per trip
    // (VehicleRoutePlan::hasReloads). A reload stop has no demand, no demands,
    // no group and no pickup (checkSchedulesAndLoads), does not count toward
    // Vehicle::maxStops, and is optional (unassignedPenalty). It is usually at
    // a depot's location, and its service duration is the time to load.
    bool reload = false;
    // A backhaul (collection) visit: its load (demand and demands) is picked
    // up here and carried to the end of its trip, i.e. the end depot, the next
    // reload stop or, on an open route, the last stop. The capacity costs then
    // hold the most a route carries at any one point
    // (VehicleRoutePlan::hasBackhauls). A backhaul visit is no reload stop,
    // has no pickup and is no other visit's pickup (checkSchedulesAndLoads).
    // On a vehicle with Vehicle::backhaulsLast it comes after every delivery
    // of its trip (backhaulOrderCost).
    bool backhaul = false;

    // Whether the visit unloads cargo the vehicle brought from the depot: no
    // backhaul, no reload stop, no pickup on the route, and some demand above
    // 0. These are the visits a backhaul waits behind on a rear-loaded
    // vehicle (Vehicle::backhaulsLast); a pickup-and-delivery visit, or one
    // with nothing to unload, may go anywhere.
    bool deliversDepotLoad() const {
        if (backhaul || reload || pickupVisitIndex >= 0) return false;
        if (demand > 0) return true;
        return std::any_of(demands.begin(), demands.end(), [](int d) { return d > 0; });
    }

    // --- derived (recomputed by ScoreCalculator::updateShadowVariables) ---
    int vehicleIndex = -1;  // -1 == unassigned
    Seconds arrivalTime = NULL_TIME;

    // Several windows the visit may be served in, in time order and not
    // overlapping, instead of the one [minStartTime, maxEndTime]. Empty (the
    // default): that one window. Given, minStartTime and maxEndTime are the
    // first window's start and the last one's end (checkSchedulesAndLoads sets
    // them), which is what the code that reads one window sees.
    std::vector<TimeWindow> timeWindows = {};
    // Demand in each extra capacity dimension (Vehicle::capacities); a
    // dimension past the end of the list is 0.
    std::vector<int> demands = {};

    // When service starts on an arrival at `arrival`: at once inside a window,
    // else when the next window opens. With several windows that is the first
    // window whose deadline the arrival still meets (arrival + service <=
    // end); when it meets none, the last window's.
    Seconds serviceStart(Seconds arrival) const {
        if (timeWindows.empty()) return std::max(arrival, minStartTime);
        for (const TimeWindow& window : timeWindows) {
            if (arrival + serviceDuration <= window.end) return std::max(arrival, window.start);
        }
        return std::max(arrival, timeWindows.back().start);
    }

    // The seconds by which a service begun on an arrival at `arrival` ends
    // past its deadline, measured from the arrival (0 or less = on time): past
    // maxEndTime, or with several windows past the last window's end when the
    // arrival meets no window's deadline.
    Seconds overrun(Seconds arrival) const {
        const Seconds finished = arrival + serviceDuration;
        if (timeWindows.empty()) return finished - maxEndTime;
        for (const TimeWindow& window : timeWindows) {
            if (finished <= window.end) return 0;
        }
        return finished - timeWindows.back().end;
    }
};

// ---------------------------------------------------------------------------
// ProfileVisits
// ---------------------------------------------------------------------------
// What one kind of vehicle may serve: the visits it may not
// (profileForbiddenVisitCost, hard) and the visits it is preferred for
// (profilePreferredVisitCost, soft). A vehicle names its entry with
// Vehicle::profileVisitsIndex. Both lists hold indices into
// VehicleRoutePlan::visits in strictly increasing order, and no index is in
// both (checkProfileVisits in solver.hpp refuses anything else).
struct ProfileVisits {
    std::vector<int> forbiddenVisitIndices;
    std::vector<int> preferredVisitIndices;
};

// ---------------------------------------------------------------------------
// Vehicle  (the list owner)
// ---------------------------------------------------------------------------
// visitIndices is the decision: the ordered list of visits this vehicle
// services. A visit may appear in no vehicle's list at all (see
// VehicleRoutePlan::unassignedVisitIndices).
// A field added here that a constraint reads must also be compared in
// SolutionTraits<VehicleRoutePlan>::lists_alike (below), or vehicles that differ in it count as
// alike and the moves into an empty vehicle skip all but one of them. vrp_plugin_test counts the
// fields (fieldCount<Vehicle>), so a new one fails the test build until that count is raised;
// a field renamed or replaced keeps the count and needs the same check by hand.
struct Vehicle {
    std::string id;
    int capacity = 0;
    // Where the route starts, and where it ends: -1 for an open route, which
    // ends at its last visit, so no closing leg is driven or counted toward
    // the route end time. Two vehicles may share a depot's location.
    int startLocationIndex = -1;
    int endLocationIndex = -1;
    // Which of the plan's matrices this vehicle drives on (its profile).
    int profileIndex = 0;
    // Which entry of VehicleRoutePlan::profileVisits says what it may serve;
    // -1 (the default) for none: it may serve every visit and is preferred
    // for none.
    int profileVisitsIndex = -1;
    Seconds departureTime = 0;
    // Optional route policies. Non-positive means disabled.
    Seconds maxTravelTime = 0;
    Seconds maxRouteDuration = 0;
    Seconds maxEndTime = 0;
    int maxStops = 0;
    double minLoadRatio = 0.0;
    double fixedCost = 0.0;
    double maxRouteRadiusMeters = 0.0;
    // What one driving meter of this vehicle costs in travelDistanceCost (1.0, the default,
    // counts the meters as they are). Not a policy: it is read only when that cost is weighted.
    double unitDistanceCost = 1.0;
    std::vector<int> visitIndices;  // ordered route

    // Extra capacity dimensions (weight, volume, ...) beside `capacity`,
    // scored by vehicleCapacitiesCost against Visit::demands. Every vehicle
    // of a plan lists the same number (checkSchedulesAndLoads).
    std::vector<int> capacities = {};
    // The driver's breaks, taken in this order (earliestStart never
    // decreases): see walkSchedule in vrp/model/schedule.hpp for where a
    // route takes each one, and vehicleBreakCost for one that starts late.
    std::vector<Break> breaks = {};
    // A rear-loaded vehicle: within each trip every backhaul visit
    // (Visit::backhaul) comes after every visit that delivers a depot load
    // (Visit::deliversDepotLoad), so nothing collected blocks what is still
    // to be unloaded (backhaulOrderCost). False (the default) mixes them
    // freely, as a side-opening vehicle may.
    bool backhaulsLast = false;

    // --- derived (recomputed by ScoreCalculator::updateShadowVariables) ---
    // Per break: when it starts, NULL_TIME when the route does not take it (an
    // idle vehicle, or a route over before the break's earliest start), and
    // how many of the route's visits come before it (-1 when not taken).
    std::vector<Seconds> breakStartTimes = {};
    std::vector<int> breakPositions = {};

    bool returnsToDepot() const { return endLocationIndex >= 0; }

    // The closing leg from the last visit to the end depot in `matrix` (one
    // of this vehicle's profile), or 0 for an open route. Callers charge it
    // only for a route with visits: an idle vehicle drives nothing, even when
    // its two depots differ. Every scoring path charges the closing leg
    // through this one helper so the monolithic, incremental and plugin costs
    // cannot drift.
    std::int64_t endLeg(const Matrix& matrix, int lastLocation) const {
        return returnsToDepot() ? matrix[static_cast<std::size_t>(lastLocation)]
                                        [static_cast<std::size_t>(endLocationIndex)]
                                : 0;
    }
};

// ---------------------------------------------------------------------------
// VehicleRoutePlan  (the solution)
// ---------------------------------------------------------------------------
struct VehicleRoutePlan {
    std::string name;
    std::vector<Location> locations;
    std::vector<Vehicle> vehicles;
    std::vector<Visit> visits;

    // The unassigned pool. A visit may be left unassigned, but the engine's
    // sequence shape requires every
    // element to live in exactly one list, so the pool is materialized as one
    // extra virtual list at index vehicles.size() (see the SolutionTraits
    // below). Everything in it is unassigned: it has no route, no arrival
    // times, and contributes only the medium unassigned penalty.
    //
    // Callers building a plan by hand may leave this empty and let
    // rebuildUnassignedPool() fill it — Solver::solve does that itself.
    std::vector<int> unassignedVisitIndices;

    // One driving-seconds and one driving-meters matrix per profile
    // (Vehicle::profileIndex), each square over the locations. Given by the
    // caller, or filled from the coordinates by HaversineDrivingTimeCalculator.
    std::vector<Matrix> durationMatrices;
    std::vector<Matrix> distanceMatrices;

    // The visits each kind of vehicle may not serve or is preferred for (see
    // ProfileVisits); empty for a plan without such lists.
    std::vector<ProfileVisits> profileVisits;

    // True once checkSchedulesAndLoads has found no visit with several windows:
    // the schedule walk (vrp/model/schedule.hpp) then reads minStartTime alone
    // and skips Visit::timeWindows, which sits on another cache line. False
    // (the default, and on a plan that has such a visit) takes the general
    // walk, which is right for any plan. Every solve and score entry point runs
    // the check first, so a plan changed between two of them is re-read.
    bool oneWindowEach = false;
    // True once checkSchedulesAndLoads has found a visit whose load is picked
    // up on the route, a backhaul or a reload stop (hasLoadProfiles): the insertion scan
    // (visit_insertion.hpp) then holds each route's load profile instead of
    // its summed demand. False (the default) takes the summed demand, which
    // is never below the peak of a plan without reload stops.
    bool loadProfiles = false;

    Score score;

    // The entry of `vehicle`, or nullptr when it names none.
    const ProfileVisits* profileVisitsOf(const Vehicle& vehicle) const {
        return vehicle.profileVisitsIndex < 0
                       ? nullptr
                       : &profileVisits[static_cast<std::size_t>(vehicle.profileVisitsIndex)];
    }
    // Whether vehicle `vehicleIndex` may not serve visit `visitIndex`: a
    // binary search of its sorted forbidden list, for the operators that place
    // visits from the plan (the constraint components keep a table instead).
    bool forbids(int vehicleIndex, int visitIndex) const {
        const ProfileVisits* entry =
                profileVisitsOf(vehicles[static_cast<std::size_t>(vehicleIndex)]);
        return entry != nullptr &&
               std::binary_search(entry->forbiddenVisitIndices.begin(),
                                  entry->forbiddenVisitIndices.end(), visitIndex);
    }
    // Whether some vehicle names a profile entry with a visit in one of its
    // lists. Such a plan is scored with the constraint assembly, which holds
    // the two profile visit constraints; the core constraints do not read the
    // lists.
    bool hasProfileVisits() const { return hasForbiddenVisits() || hasPreferredVisits(); }
    // Whether some vehicle's entry forbids a visit / prefers one.
    bool hasForbiddenVisits() const {
        for (const Vehicle& vehicle : vehicles) {
            const ProfileVisits* entry = profileVisitsOf(vehicle);
            if (entry != nullptr && !entry->forbiddenVisitIndices.empty()) return true;
        }
        return false;
    }
    bool hasPreferredVisits() const {
        for (const Vehicle& vehicle : vehicles) {
            const ProfileVisits* entry = profileVisitsOf(vehicle);
            if (entry != nullptr && !entry->preferredVisitIndices.empty()) return true;
        }
        return false;
    }

    const Matrix& durationsOf(const Vehicle& vehicle) const {
        return durationMatrices[static_cast<std::size_t>(vehicle.profileIndex)];
    }
    const Matrix& distancesOf(const Vehicle& vehicle) const {
        return distanceMatrices[static_cast<std::size_t>(vehicle.profileIndex)];
    }
    Seconds drivingTime(const Vehicle& vehicle, int fromLocation, int toLocation) const {
        return durationsOf(vehicle)[static_cast<std::size_t>(fromLocation)]
                                   [static_cast<std::size_t>(toLocation)];
    }

    // The legs between consecutive visits of elements[begin, end) in
    // `matrix`, walked backwards when `reversed`: what a run of one route
    // drives inside another vehicle's route when the two profiles differ.
    std::int64_t runLegs(const Matrix& matrix, const std::vector<int>& elements, std::size_t begin,
                         std::size_t end, bool reversed) const {
        std::int64_t total = 0;
        for (std::size_t k = begin + 1; k < end; ++k) {
            const auto a = static_cast<std::size_t>(
                    visits[static_cast<std::size_t>(elements[k - 1])].locationIndex);
            const auto b = static_cast<std::size_t>(
                    visits[static_cast<std::size_t>(elements[k])].locationIndex);
            total += reversed ? matrix[b][a] : matrix[a][b];
        }
        return total;
    }

    // Whether some group (Visit::groupIndex) holds two visits or more. Such a
    // plan is scored with the constraint assembly, which holds the two group
    // rules; a visit alone in its group has nobody to be kept with, so groups
    // of one change nothing.
    bool hasVisitGroups() const {
        std::unordered_set<int> seen;
        for (const Visit& visit : visits) {
            if (visit.groupIndex >= 0 && !seen.insert(visit.groupIndex).second) return true;
        }
        return false;
    }

    // Whether some visit has two windows or more / some vehicle breaks / some
    // vehicle has an extra capacity dimension. Such a plan is scored with the
    // constraint assembly: the four core constraints read none of them.
    bool hasTimeWindows() const {
        for (const Visit& visit : visits) {
            if (visit.timeWindows.size() > 1) return true;
        }
        return false;
    }
    bool hasBreaks() const {
        for (const Vehicle& vehicle : vehicles) {
            if (!vehicle.breaks.empty()) return true;
        }
        return false;
    }
    // Whether some visit's load is picked up on the route
    // (Visit::pickupVisitIndex). The capacity costs then hold each route's
    // peak load, which only the constraint assembly computes; such a visit is
    // in a group of two or more anyway (hasVisitGroups).
    bool hasPickups() const {
        for (const Visit& visit : visits) {
            if (visit.pickupVisitIndex >= 0) return true;
        }
        return false;
    }
    // Whether some visit is a reload stop (Visit::reload): the capacity costs
    // then hold each route's peak load, per trip, which only the constraint
    // assembly computes.
    bool hasReloads() const {
        for (const Visit& visit : visits) {
            if (visit.reload) return true;
        }
        return false;
    }
    // Whether some visit is a backhaul (Visit::backhaul): the capacity costs
    // then hold each route's peak load, which only the constraint assembly
    // computes.
    bool hasBackhauls() const {
        for (const Visit& visit : visits) {
            if (visit.backhaul) return true;
        }
        return false;
    }
    // Whether some vehicle keeps its backhauls last (Vehicle::backhaulsLast):
    // backhaulOrderCost, in the constraint assembly, then has something to
    // price.
    bool hasBackhaulsLast() const {
        for (const Vehicle& vehicle : vehicles) {
            if (vehicle.backhaulsLast) return true;
        }
        return false;
    }
    // Whether a route's load is a profile along it rather than its summed
    // demand: loads picked up on the route, backhauls or reload stops.
    bool hasLoadProfiles() const { return hasPickups() || hasReloads() || hasBackhauls(); }
    bool hasCapacityDimensions() const {
        for (const Vehicle& vehicle : vehicles) {
            if (!vehicle.capacities.empty()) return true;
        }
        return false;
    }

    // Puts every visit that no vehicle services into the unassigned pool, so
    // the plan satisfies the engine's "every element is in exactly one list"
    // invariant. Idempotent.
    void rebuildUnassignedPool() {
        std::vector<char> routed(visits.size(), 0);
        for (const Vehicle& vehicle : vehicles) {
            for (int visitIndex : vehicle.visitIndices)
                routed[static_cast<std::size_t>(visitIndex)] = 1;
        }
        unassignedVisitIndices.clear();
        for (std::size_t i = 0; i < visits.size(); ++i) {
            if (!routed[i]) unassignedVisitIndices.push_back(static_cast<int>(i));
        }
    }
};

}  // namespace vrp

// ---------------------------------------------------------------------------
// SolutionTraits specialization
// ---------------------------------------------------------------------------
// The vehicles are the list owners and the visits are the elements — plus ONE
// extra list at index vehicles.size() holding the unassigned visits.
//
// Why the extra list rather than "an element in no list": the engine's sequence
// moves index elements by (list, position) and assume every element is
// reachable, so genuinely-unassigned elements would be invisible to relocate,
// swap and the LNS ruin — the solver could never assign a dropped visit back,
// nor drop an unprofitable one. Modelling the pool as a real list makes
// assignment and unassignment ordinary relocate moves, which is what lets the
// medium-level unassignedVisitsCost constraint actually be optimized.
template <>
struct optimaru::SolutionTraits<vrp::VehicleRoutePlan> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;

    // The index of the virtual unassigned-pool list.
    static int unassigned_list(const vrp::VehicleRoutePlan& s) {
        return static_cast<int>(s.vehicles.size());
    }

    static int list_count(const vrp::VehicleRoutePlan& s) {
        return static_cast<int>(s.vehicles.size()) + 1;
    }
    static int element_count(const vrp::VehicleRoutePlan& s) {
        return static_cast<int>(s.visits.size());
    }

    static std::vector<int>& list_of(vrp::VehicleRoutePlan& s, int listIndex) {
        return listIndex == unassigned_list(s) ? s.unassignedVisitIndices
                                               : s.vehicles[listIndex].visitIndices;
    }
    static const std::vector<int>& list_of(const vrp::VehicleRoutePlan& s, int listIndex) {
        return listIndex == unassigned_list(s) ? s.unassignedVisitIndices
                                               : s.vehicles[listIndex].visitIndices;
    }

    static int list_size(const vrp::VehicleRoutePlan& s, int listIndex) {
        return static_cast<int>(list_of(s, listIndex).size());
    }
    static int element_at(const vrp::VehicleRoutePlan& s, int listIndex, int position) {
        return list_of(s, listIndex)[static_cast<std::size_t>(position)];
    }
    static void insert_element(vrp::VehicleRoutePlan& s, int listIndex, int position, int element) {
        std::vector<int>& list = list_of(s, listIndex);
        list.insert(list.begin() + position, element);
    }
    static int remove_element(vrp::VehicleRoutePlan& s, int listIndex, int position) {
        std::vector<int>& list = list_of(s, listIndex);
        const int element = list[static_cast<std::size_t>(position)];
        list.erase(list.begin() + position);
        return element;
    }
    static void reverse_segment(vrp::VehicleRoutePlan& s, int listIndex, int first, int last) {
        std::vector<int>& list = list_of(s, listIndex);
        std::reverse(list.begin() + first, list.begin() + last + 1);
    }

    // Two vehicles that differ in nothing but their id and route (the pool is alike to no
    // vehicle): every built-in constraint costs a route the same on either, so the moves into
    // an empty vehicle try one of each kind. A constraint that tells such vehicles apart (a
    // table keyed by vehicle, as a zone or a skill) keeps tells_alike_lists_apart() true, its
    // default, and the moves then try every empty vehicle.
    static bool lists_alike(const vrp::VehicleRoutePlan& s, int a, int b) {
        const int pool = unassigned_list(s);
        if (a == pool || b == pool) return a == b;
        const vrp::Vehicle& x = s.vehicles[static_cast<std::size_t>(a)];
        const vrp::Vehicle& y = s.vehicles[static_cast<std::size_t>(b)];
        return x.capacity == y.capacity && x.startLocationIndex == y.startLocationIndex &&
               x.endLocationIndex == y.endLocationIndex && x.profileIndex == y.profileIndex &&
               x.profileVisitsIndex == y.profileVisitsIndex && x.departureTime == y.departureTime &&
               x.maxTravelTime == y.maxTravelTime && x.maxRouteDuration == y.maxRouteDuration &&
               x.maxEndTime == y.maxEndTime && x.maxStops == y.maxStops &&
               x.minLoadRatio == y.minLoadRatio && x.fixedCost == y.fixedCost &&
               x.maxRouteRadiusMeters == y.maxRouteRadiusMeters &&
               x.unitDistanceCost == y.unitDistanceCost && x.capacities == y.capacities &&
               x.breaks.empty() && y.breaks.empty() && x.backhaulsLast == y.backhaulsLast;
    }
};

// ---------------------------------------------------------------------------
// Medium fold registration
// ---------------------------------------------------------------------------
// The decomposed calculator folds its medium accumulator with the domain's
// kMediumFold (see the Score adapter above).
template <>
struct optimaru::MediumFoldOf<vrp::VehicleRoutePlan> {
    static constexpr optimaru::MediumFold value = vrp::kMediumFold;
};

#endif  // VRP_DOMAIN_HPP
