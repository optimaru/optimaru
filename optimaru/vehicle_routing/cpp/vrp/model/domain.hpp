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
#include "optimaru/utils/shared.hpp"

namespace vrp {

// Seconds from the start of the day.
using Seconds = std::int64_t;
using Meters = std::int64_t;

constexpr Seconds NULL_TIME = -1;  // no time (e.g. an unassigned visit)

// Driving seconds or meters from row to column, by Location::index.
using Matrix = std::vector<std::vector<std::int64_t>>;

// Hard, medium, soft: compared in that order, 0 = no cost, higher is better.
//
// The engine's Score has only (int64 hard, double soft), so medium is folded into soft:
//
//   engine.soft = medium * kMediumUnit + soft
//
// Medium and soft are integers. The order holds, and the double is exact, while |soft| < 10^9 (~31
// years of driving) and |medium| < 9 * 10^6 minutes. MediumFoldOf<VehicleRoutePlan> at the end of
// this header gives the same constant to the calculator, so the weight of a medium constraint is in
// medium units.
constexpr std::int64_t kMediumUnit = 1000000000LL;  // 10^9
constexpr optimaru::MediumFold kMediumFold =
        optimaru::MediumFold::into_soft(static_cast<double>(kMediumUnit));

using Score = optimaru::HardMediumSoftScore;

// On the medium or soft level of Solver::Config::target_score: compare hard only.
// stop_at_first_feasible passes (0, kNoLevelFloor, kNoLevelFloor).
using optimaru::kNoLevelFloor;

inline optimaru::Score toEngineScore(const Score& s) {
    return optimaru::to_engine_score(kMediumFold, s);
}

// The engine form of a score limit (Solver::Config::target_score).
inline optimaru::Score toEngineScoreLimit(const Score& limit) {
    return optimaru::to_engine_score_limit(kMediumFold, limit);
}

inline Score fromEngineScore(const optimaru::Score& e) {
    return optimaru::from_engine_score(kMediumFold, e);
}

// A distinct point (depot or visit), referenced by its index into the matrices.
struct Location {
    double latitude = 0.0;
    double longitude = 0.0;
    int index = -1;  // row/column into every matrix
};

// A window of a visit: service starts at `start` at the earliest, and arrival + service duration
// should be at most `end` (measured from the arrival, see maxEndTimeCost).
struct TimeWindow {
    Seconds start = 0;
    Seconds end = 0;
};

// A driver's break: starts between earliestStart and latestStart and lasts `duration` seconds (see
// Vehicle::breaks).
struct Break {
    Seconds earliestStart = 0;
    Seconds latestStart = 0;
    Seconds duration = 0;
};

// A visit, the element of the routes. vehicleIndex and arrivalTime are derived from the routes.
struct Visit {
    std::string id;
    std::string name;
    int locationIndex = -1;
    int demand = 0;
    Seconds minStartTime = 0;
    Seconds maxEndTime = 0;
    Seconds serviceDuration = 0;  // seconds

    // Medium cost of leaving the visit unassigned, in minutes. kUnassignedPenaltyAuto = its service
    // duration in whole minutes. Set it when services are short: with a penalty of 0, leaving the
    // visit out costs nothing.
    static constexpr Seconds kUnassignedPenaltyAuto = -1;
    std::int64_t unassignedPenaltyMinutes = kUnassignedPenaltyAuto;

    // The penalty charged. A reload stop costs nothing by default: it is an optional extra trip.
    std::int64_t unassignedPenalty() const {
        if (unassignedPenaltyMinutes != kUnassignedPenaltyAuto) return unassignedPenaltyMinutes;
        return reload ? 0 : serviceDuration / 60;
    }

    // The group (-1 = none). The visits of a group ride one vehicle together, or all stay
    // unassigned (visitGroupCost).
    int groupIndex = -1;
    // The visits of its group this one comes after on the route (visitOrderCost), a partial order
    // on the group.
    std::vector<int> afterVisitIndices = {};
    // The visit where this one's load (demand and demands) is picked up, one of afterVisitIndices;
    // -1 = loaded at the depot. The vehicle carries the load only between the two, so the capacity
    // costs count the most a route carries at any one point (VehicleRoutePlan::hasPickups).
    int pickupVisitIndex = -1;
    // A reload stop: the vehicle unloads what it carries from the depot and takes on the depot
    // loads of the visits up to its next reload stop (or the end of the route). Loads picked up on
    // the route ride on. The capacity costs count the most a route carries at any one point
    // (VehicleRoutePlan::hasReloads).
    //
    // It has no demand, demands, group or pickup (checkSchedulesAndLoads), does not count toward
    // Vehicle::maxStops and is optional (unassignedPenalty). It is usually at a depot's location;
    // its service duration is the time to load.
    bool reload = false;
    // A collection: its load (demand and demands) is picked up here and carried to the end of its
    // trip (the end depot, the next reload stop, or the last stop of an open route). The capacity
    // costs count the most a route carries at any one point (VehicleRoutePlan::hasBackhauls). It is
    // no reload stop, has no pickup and is no other visit's pickup. With Vehicle::backhaulsLast it
    // comes after the deliveries of its trip (backhaulOrderCost).
    bool backhaul = false;

    // Whether the visit unloads cargo from the depot: some demand, no backhaul, no reload stop, no
    // pickup on the route. A backhaul of a rear-loaded vehicle waits for these.
    bool deliversDepotLoad() const {
        if (backhaul || reload || pickupVisitIndex >= 0) return false;
        if (demand > 0) return true;
        return std::any_of(demands.begin(), demands.end(), [](int d) { return d > 0; });
    }

    // Derived, written by ScoreCalculator::updateShadowVariables.
    int vehicleIndex = -1;  // -1 == unassigned
    Seconds arrivalTime = NULL_TIME;

    // Several windows, in time order without overlap, instead of the one [minStartTime, maxEndTime]
    // (empty). checkSchedulesAndLoads sets those two to the first start and the last end.
    std::vector<TimeWindow> timeWindows = {};
    // Demand per extra capacity dimension (Vehicle::capacities); a missing entry is 0.
    std::vector<int> demands = {};

    // When service starts on an arrival at `arrival`: at once inside a window, else when it opens.
    // With several windows: the first whose end the arrival still meets (arrival + service <= end),
    // or the last when it meets none.
    Seconds serviceStart(Seconds arrival) const {
        if (timeWindows.empty()) return std::max(arrival, minStartTime);
        for (const TimeWindow& window : timeWindows) {
            if (arrival + serviceDuration <= window.end) return std::max(arrival, window.start);
        }
        return std::max(arrival, timeWindows.back().start);
    }

    // Seconds by which arrival + service duration passes the deadline (<= 0 = on time). With
    // several windows: past the last end when the arrival meets no window.
    Seconds overrun(Seconds arrival) const {
        const Seconds finished = arrival + serviceDuration;
        if (timeWindows.empty()) return finished - maxEndTime;
        for (const TimeWindow& window : timeWindows) {
            if (finished <= window.end) return 0;
        }
        return finished - timeWindows.back().end;
    }
};

// The visits one kind of vehicle may not serve (profileForbiddenVisitCost) and those it is
// preferred for (profilePreferredVisitCost), named by Vehicle::profileVisitsIndex. Both lists hold
// indices into VehicleRoutePlan::visits in strictly increasing order, none in both
// (checkProfileVisits).
struct ProfileVisits {
    std::vector<int> forbiddenVisitIndices;
    std::vector<int> preferredVisitIndices;
};

// A vehicle. visitIndices, its route, is the decision.
//
// A new field that a constraint reads must also be compared in
// SolutionTraits<VehicleRoutePlan>::lists_alike below, or the search skips empty vehicles that
// differ in it. vrp_plugin_test counts the fields, so an added one fails until that count is
// raised; a renamed or replaced one needs the check by hand.
struct Vehicle {
    std::string id;
    int capacity = 0;
    // endLocationIndex -1 = an open route: it ends at its last visit, and no closing leg is driven
    // or timed.
    int startLocationIndex = -1;
    int endLocationIndex = -1;
    // The matrices this vehicle drives on.
    int profileIndex = 0;
    // The entry of VehicleRoutePlan::profileVisits; -1 = none: it may serve every visit and is
    // preferred for none.
    int profileVisitsIndex = -1;
    Seconds departureTime = 0;
    // Optional limits; <= 0 = none.
    Seconds maxTravelTime = 0;
    Seconds maxRouteDuration = 0;
    Seconds maxEndTime = 0;
    int maxStops = 0;
    double minLoadRatio = 0.0;
    double fixedCost = 0.0;
    double maxRouteRadiusMeters = 0.0;
    // What one driving meter costs in travelDistanceCost.
    double unitDistanceCost = 1.0;
    std::vector<int> visitIndices;  // ordered route

    // Extra capacity dimensions (weight, volume, ...) against Visit::demands
    // (vehicleCapacitiesCost). Every vehicle of a plan lists the same number.
    std::vector<int> capacities = {};
    // The driver's breaks in the order they are taken (earliestStart never decreases); walkSchedule
    // in vrp/model/schedule.hpp says where.
    std::vector<Break> breaks = {};
    // A rear-loaded vehicle: in each trip every backhaul comes after the visits with
    // Visit::deliversDepotLoad (backhaulOrderCost). False mixes them.
    bool backhaulsLast = false;

    // Derived, written by ScoreCalculator::updateShadowVariables. Per break: its start (NULL_TIME =
    // not taken) and how many of the route's visits come before it (-1 = not taken).
    std::vector<Seconds> breakStartTimes = {};
    std::vector<int> breakPositions = {};

    bool returnsToDepot() const { return endLocationIndex >= 0; }

    // The leg from the last visit to the end depot, 0 for an open route. Charge it only for a route
    // with visits: an idle vehicle drives nothing, even when its two depots differ.
    std::int64_t endLeg(const Matrix& matrix, int lastLocation) const {
        return returnsToDepot() ? matrix[static_cast<std::size_t>(lastLocation)]
                                        [static_cast<std::size_t>(endLocationIndex)]
                                : 0;
    }
};

// The problem and its solution.
struct VehicleRoutePlan {
    std::string name;
    std::vector<Location> locations;
    std::vector<Vehicle> vehicles;
    std::vector<Visit> visits;

    // The visits in no route. The engine needs every element in exactly one list, so they form one
    // extra list at index vehicles.size() (SolutionTraits below). May be left empty when building a
    // plan by hand: rebuildUnassignedPool() fills it, and so does Solver::solve.
    std::vector<int> unassignedVisitIndices;

    // One matrix per profile (Vehicle::profileIndex), square over the locations: given, or filled
    // from the coordinates by HaversineDrivingTimeCalculator. Copies of the plan share them.
    std::vector<optimaru::Shared<Matrix>> durationMatrices;
    std::vector<optimaru::Shared<Matrix>> distanceMatrices;

    // See ProfileVisits; empty when no vehicle needs one.
    std::vector<ProfileVisits> profileVisits;

    // No visit has several windows. Set by checkSchedulesAndLoads; the schedule walk then skips
    // Visit::timeWindows, which is on another cache line. False is right for any plan, only slower.
    bool oneWindowEach = false;
    // Some visit has a pickup, is a backhaul or is a reload stop. Set by checkSchedulesAndLoads;
    // the insertion scan (visit_insertion.hpp) then keeps each route's load profile instead of its
    // summed demand. The sum is never below the peak without reload stops.
    bool loadProfiles = false;

    Score score;

    // nullptr when the vehicle names no entry.
    const ProfileVisits* profileVisitsOf(const Vehicle& vehicle) const {
        return vehicle.profileVisitsIndex < 0
                       ? nullptr
                       : &profileVisits[static_cast<std::size_t>(vehicle.profileVisitsIndex)];
    }
    // Whether vehicle `vehicleIndex` may not serve visit `visitIndex`. A binary search, for the
    // operators; the constraints keep a table.
    bool forbids(int vehicleIndex, int visitIndex) const {
        const ProfileVisits* entry =
                profileVisitsOf(vehicles[static_cast<std::size_t>(vehicleIndex)]);
        return entry != nullptr &&
               std::binary_search(entry->forbiddenVisitIndices.begin(),
                                  entry->forbiddenVisitIndices.end(), visitIndex);
    }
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

    // Sum of the legs between consecutive visits of elements[begin, end), driven backwards when
    // `reversed`.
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

    // Whether some group holds two visits or more. A group of one changes nothing.
    bool hasVisitGroups() const {
        std::unordered_set<int> seen;
        for (const Visit& visit : visits) {
            if (visit.groupIndex >= 0 && !seen.insert(visit.groupIndex).second) return true;
        }
        return false;
    }

    // Whether some visit has several windows / some vehicle has breaks / some vehicle has extra
    // capacity dimensions.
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
    // Whether some visit's load is picked up on the route.
    bool hasPickups() const {
        for (const Visit& visit : visits) {
            if (visit.pickupVisitIndex >= 0) return true;
        }
        return false;
    }
    bool hasReloads() const {
        for (const Visit& visit : visits) {
            if (visit.reload) return true;
        }
        return false;
    }
    bool hasBackhauls() const {
        for (const Visit& visit : visits) {
            if (visit.backhaul) return true;
        }
        return false;
    }
    bool hasBackhaulsLast() const {
        for (const Vehicle& vehicle : vehicles) {
            if (vehicle.backhaulsLast) return true;
        }
        return false;
    }
    // Whether a route's load varies along it, so that the capacity costs need the peak instead of
    // the sum.
    bool hasLoadProfiles() const { return hasPickups() || hasReloads() || hasBackhauls(); }
    bool hasCapacityDimensions() const {
        for (const Vehicle& vehicle : vehicles) {
            if (!vehicle.capacities.empty()) return true;
        }
        return false;
    }

    // Puts every visit that is in no route into unassignedVisitIndices.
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

// The lists are the vehicles plus one at index vehicles.size() with the unassigned visits; the
// elements are the visits. The engine's moves reach an element by (list, position), so with this
// extra list assigning and unassigning a visit are ordinary relocate moves.
template <>
struct optimaru::SolutionTraits<vrp::VehicleRoutePlan> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;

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

    // Whether two vehicles differ only in id and route, so that every built-in constraint costs a
    // route the same on both. The moves into an empty vehicle then try one of each kind. A
    // constraint that tells such vehicles apart (a zone or a skill per vehicle) keeps
    // tells_alike_lists_apart() true, the default, and every empty vehicle is tried.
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

// The decomposed calculator folds the medium level with the domain's kMediumFold.
template <>
struct optimaru::MediumFoldOf<vrp::VehicleRoutePlan> {
    static constexpr optimaru::MediumFold value = vrp::kMediumFold;
};

#endif  // VRP_DOMAIN_HPP
