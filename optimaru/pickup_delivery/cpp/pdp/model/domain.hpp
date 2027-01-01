#ifndef PDP_DOMAIN_HPP
#define PDP_DOMAIN_HPP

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

namespace pdp {

// Pickup and delivery with time windows (PDPTW): requests, each a (pickup, dropoff) pair of stops
// that one vehicle serves, pickup first, within its capacity all along the route.

using Seconds = std::int64_t;
using Meters = std::int64_t;

constexpr Seconds NULL_TIME = -1;

// Driving seconds or meters from row to column, by Location::index.
using Matrix = std::vector<std::vector<std::int64_t>>;

// Hard, medium, soft, folded into the engine's Score as in vehicle routing (vrp/model/domain.hpp
// gives the bounds):
//
//   engine.soft = medium * kMediumUnit + soft
//
// MediumFoldOf<PdpRoutePlan> at the end of this header gives the same constant to the calculator,
// so the weight of a medium constraint is in medium units.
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

struct Location {
    double latitude = 0.0;
    double longitude = 0.0;
    int index = -1;
};

// One stop, the element of the routes: the pickup or the dropoff of request `deliveryIndex`.
struct Node {
    std::string id;
    int locationIndex = -1;
    Seconds minStartTime = 0;  // time window open
    Seconds maxEndTime = 0;    // time window close
    Seconds serviceDuration = 0;
    int deliveryIndex = -1;  // which Delivery this node belongs to
    bool pickup = false;     // true = pickup, false = dropoff

    // Derived, written by ScoreCalculator::updateShadowVariables.
    int vehicleIndex = -1;
    Seconds arrivalTime = NULL_TIME;
};

// A request. Its demand is on board from the pickup to the dropoff, so the capacity limits the load
// at each point of the route, not the route's total.
struct Delivery {
    std::string id;
    int pickupNodeIndex = -1;
    int dropoffNodeIndex = -1;
    int demand = 0;
    // When the request was placed, in plan seconds; negative when before the plan's start.
    Seconds orderTime = 0;
    // -1 = any.
    int requiredVehicleIndex = -1;
    // The group (-1 = none). The requests of a group ride one vehicle together, or all stay
    // unassigned (requestGroupCost).
    int groupIndex = -1;
};

// The requests one kind of vehicle may not carry (profileForbiddenRequestCost) and those it is
// preferred for (profilePreferredRequestCost), named by Vehicle::profileRequestsIndex. Both lists
// hold indices into PdpRoutePlan::deliveries in strictly increasing order, none in both
// (checkProfileRequests).
struct ProfileRequests {
    std::vector<int> forbiddenRequestIndices;
    std::vector<int> preferredRequestIndices;
};

// A vehicle. nodeIndices, its route, is the decision.
struct Vehicle {
    std::string id;
    int capacity = 0;
    // endLocationIndex -1 = an open route: it ends at its last stop, and no closing leg is driven
    // or timed.
    int startLocationIndex = -1;
    int endLocationIndex = -1;
    // The matrices this vehicle drives on.
    int profileIndex = 0;
    // The entry of PdpRoutePlan::profileRequests; -1 = none: it may carry every request and is
    // preferred for none.
    int profileRequestsIndex = -1;
    Seconds departureTime = 0;
    // Optional limits; <= 0 = none.
    Seconds maxTravelTime = 0;
    Seconds maxRouteDuration = 0;
    Seconds maxEndTime = 0;
    int maxStops = 0;
    double minLoadRatio = 0.0;
    double fixedCost = 0.0;
    double maxRouteRadiusMeters = 0.0;
    std::vector<int> nodeIndices;  // ordered route of stops
    // Stops the route must start with, in order. A solve starts from the routes in nodeIndices, so
    // these are normally their first stops.
    std::vector<int> pinnedNodeIndices;

    bool returnsToDepot() const { return endLocationIndex >= 0; }

    // The leg from the last stop to the end depot, 0 for an open route. Charge it only for a route
    // with stops: an idle vehicle drives nothing, even when its two depots differ.
    std::int64_t endLeg(const Matrix& matrix, int lastLocation) const {
        return returnsToDepot() ? matrix[static_cast<std::size_t>(lastLocation)]
                                        [static_cast<std::size_t>(endLocationIndex)]
                                : 0;
    }
};

// The problem and its solution.
struct PdpRoutePlan {
    std::string name;
    std::vector<Location> locations;
    std::vector<Vehicle> vehicles;
    std::vector<Node> nodes;
    std::vector<Delivery> deliveries;

    // The stops in no route, as one extra list at index vehicles.size() (SolutionTraits below), so
    // that the engine's moves can reach them. A request is unassigned when both its stops are here;
    // with one here and one on a route it is broken, which costs hard.
    std::vector<int> unassignedNodeIndices;

    // One matrix per profile (Vehicle::profileIndex), square over the locations: given, or filled
    // from the coordinates by HaversineDrivingTimeCalculator. Copies of the plan share them.
    std::vector<optimaru::Shared<Matrix>> durationMatrices;
    std::vector<optimaru::Shared<Matrix>> distanceMatrices;

    // See ProfileRequests; empty when no vehicle needs one.
    std::vector<ProfileRequests> profileRequests;

    Score score;

    // nullptr when the vehicle names no entry.
    const ProfileRequests* profileRequestsOf(const Vehicle& vehicle) const {
        return vehicle.profileRequestsIndex < 0
                       ? nullptr
                       : &profileRequests[static_cast<std::size_t>(vehicle.profileRequestsIndex)];
    }
    // Whether vehicle `vehicleIndex` may not carry request `deliveryIndex`. A binary search, for
    // the operators; the constraints keep a table.
    bool forbids(int vehicleIndex, int deliveryIndex) const {
        const ProfileRequests* entry =
                profileRequestsOf(vehicles[static_cast<std::size_t>(vehicleIndex)]);
        return entry != nullptr &&
               std::binary_search(entry->forbiddenRequestIndices.begin(),
                                  entry->forbiddenRequestIndices.end(), deliveryIndex);
    }
    // Whether some vehicle's entry forbids a request / prefers one.
    bool hasForbiddenRequests() const {
        for (const Vehicle& vehicle : vehicles) {
            const ProfileRequests* entry = profileRequestsOf(vehicle);
            if (entry != nullptr && !entry->forbiddenRequestIndices.empty()) return true;
        }
        return false;
    }
    bool hasPreferredRequests() const {
        for (const Vehicle& vehicle : vehicles) {
            const ProfileRequests* entry = profileRequestsOf(vehicle);
            if (entry != nullptr && !entry->preferredRequestIndices.empty()) return true;
        }
        return false;
    }
    bool hasProfileRequests() const { return hasForbiddenRequests() || hasPreferredRequests(); }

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

    // The other stop of the same request.
    int partnerOf(int nodeIndex) const {
        const Node& node = nodes[static_cast<std::size_t>(nodeIndex)];
        const Delivery& delivery = deliveries[static_cast<std::size_t>(node.deliveryIndex)];
        return node.pickup ? delivery.dropoffNodeIndex : delivery.pickupNodeIndex;
    }

    // The medium cost of leaving `delivery` unassigned: its service minutes, pickup plus dropoff,
    // rounded down and at least 1. Without the minimum, a request without service time would cost
    // nothing to leave out.
    std::int64_t unassignedPenalty(const Delivery& delivery) const {
        const Node& pickup = nodes[static_cast<std::size_t>(delivery.pickupNodeIndex)];
        const Node& dropoff = nodes[static_cast<std::size_t>(delivery.dropoffNodeIndex)];
        return std::max<std::int64_t>(1, (pickup.serviceDuration + dropoff.serviceDuration) / 60);
    }

    // Whether some group holds two requests or more. A group of one changes nothing.
    bool hasRequestGroups() const {
        std::unordered_set<int> seen;
        for (const Delivery& delivery : deliveries) {
            if (delivery.groupIndex >= 0 && !seen.insert(delivery.groupIndex).second) return true;
        }
        return false;
    }

    void rebuildUnassignedPool() {
        std::vector<char> routed(nodes.size(), 0);
        for (const Vehicle& vehicle : vehicles) {
            for (int nodeIndex : vehicle.nodeIndices)
                routed[static_cast<std::size_t>(nodeIndex)] = 1;
        }
        unassignedNodeIndices.clear();
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (!routed[i]) unassignedNodeIndices.push_back(static_cast<int>(i));
        }
    }
};

}  // namespace pdp

// The lists are the vehicles plus one at index vehicles.size() with the unassigned stops; the
// elements are the stops.
template <>
struct optimaru::SolutionTraits<pdp::PdpRoutePlan> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;

    static int unassigned_list(const pdp::PdpRoutePlan& s) {
        return static_cast<int>(s.vehicles.size());
    }

    static int list_count(const pdp::PdpRoutePlan& s) {
        return static_cast<int>(s.vehicles.size()) + 1;
    }
    static int element_count(const pdp::PdpRoutePlan& s) {
        return static_cast<int>(s.nodes.size());
    }

    static std::vector<int>& list_of(pdp::PdpRoutePlan& s, int listIndex) {
        return listIndex == unassigned_list(s) ? s.unassignedNodeIndices
                                               : s.vehicles[listIndex].nodeIndices;
    }
    static const std::vector<int>& list_of(const pdp::PdpRoutePlan& s, int listIndex) {
        return listIndex == unassigned_list(s) ? s.unassignedNodeIndices
                                               : s.vehicles[listIndex].nodeIndices;
    }

    static int list_size(const pdp::PdpRoutePlan& s, int listIndex) {
        return static_cast<int>(list_of(s, listIndex).size());
    }
    static int element_at(const pdp::PdpRoutePlan& s, int listIndex, int position) {
        return list_of(s, listIndex)[static_cast<std::size_t>(position)];
    }
    static void insert_element(pdp::PdpRoutePlan& s, int listIndex, int position, int element) {
        std::vector<int>& list = list_of(s, listIndex);
        list.insert(list.begin() + position, element);
    }
    static int remove_element(pdp::PdpRoutePlan& s, int listIndex, int position) {
        std::vector<int>& list = list_of(s, listIndex);
        const int element = list[static_cast<std::size_t>(position)];
        list.erase(list.begin() + position);
        return element;
    }
    static void reverse_segment(pdp::PdpRoutePlan& s, int listIndex, int first, int last) {
        std::vector<int>& list = list_of(s, listIndex);
        std::reverse(list.begin() + first, list.begin() + last + 1);
    }
};

// The decomposed calculator folds the medium level with the domain's kMediumFold.
template <>
struct optimaru::MediumFoldOf<pdp::PdpRoutePlan> {
    static constexpr optimaru::MediumFold value = pdp::kMediumFold;
};

#endif  // PDP_DOMAIN_HPP
