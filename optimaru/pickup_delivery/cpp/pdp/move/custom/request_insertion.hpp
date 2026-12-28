#ifndef PDP_MOVE_CUSTOM_REQUEST_INSERTION_HPP
#define PDP_MOVE_CUSTOM_REQUEST_INSERTION_HPP

#include <cstdint>
#include <limits>
#include <random>
#include <vector>

#include "pdp/model/domain.hpp"

namespace pdp {

// Finds the cheapest feasible place of a whole request: pickup and dropoff on one vehicle, pickup
// first. The construction and the request moves (request_moves.hpp) use it, so none of them makes a
// half routed or split request.
//
// For every pickup slot it walks the dropoff slot forward. RouteTimeline makes one candidate O(1):
// it keeps each stop's departure, the latest arrival that keeps the rest of the route on time, and
// the load on board.
//
// Feasible is read from the plan, not from the constraints: the capacity, every time window, the
// vehicle limits that are set (maxEndTime, maxRouteDuration, maxTravelTime, maxStops), the pinned
// stops, Delivery::requiredVehicleIndex and the requests a profile forbids. The least added driving
// time wins, and the score then judges the result.
//
// The requests of a group go on one vehicle as one unit: RequestGroups knows the units, UnitPlanner
// finds their slots.

// One way to add a request to a route.
struct RequestInsertion {
    int vehicle = -1;
    // The pickup's slot in the route as it is.
    int pickupPosition = -1;
    // The dropoff's slot once the pickup is in, so always past pickupPosition.
    int dropoffPosition = -1;
    Seconds addedTravel = std::numeric_limits<Seconds>::max();

    bool found() const { return vehicle >= 0; }
};

// Blinks (Christiaens & Vanden Berghe, "Slack Induction by String Removals", 2020): a repair skips
// each candidate slot with a small probability, so it does not rebuild the same route every time.
// The gap to the next skip is drawn once, so a candidate costs one decrement. Slots are skipped
// only once a feasible one is found, so blinking never leaves a request without a place.
class Blinker {
public:
    // Never skips.
    Blinker() = default;
    // Skips each candidate with probability `rate` (0 or less: never).
    Blinker(double rate, std::mt19937_64& rng);

    bool skip() {
        if (rng_ == nullptr || --remaining_ > 0) return false;
        draw();
        return true;
    }

private:
    void draw();

    std::mt19937_64* rng_ = nullptr;
    double logKeep_ = 0.0;
    std::int64_t remaining_ = 0;
};

// The schedule of one route, in the form the insertion scan reads.
class RouteTimeline {
public:
    // Recomputes the timeline of `route` driven by `vehicleIndex`. `route` may be the vehicle's own
    // or a working copy.
    void rebuild(const PdpRoutePlan& plan, int vehicleIndex, const std::vector<int>& route);

    // Offers every feasible slot pair of `delivery` on this route; a strictly cheaper one replaces
    // `best`. No slot is skipped while `best` is empty.
    void improve(const PdpRoutePlan& plan, const Delivery& delivery, Blinker& blinker,
                 RequestInsertion& best) const;

    // The driving seconds saved by taking out the stops at these two positions (pickupPosition <
    // dropoffPosition).
    Seconds removalGain(const PdpRoutePlan& plan, int pickupPosition, int dropoffPosition) const;

    int size() const { return static_cast<int>(stops_.size()); }
    int vehicle() const { return vehicle_; }
    // Driving seconds of the route, the leg to the end depot included.
    Seconds travel() const { return travel_; }

private:
    struct Stop {
        int location = -1;
        Seconds minStart = 0;
        Seconds service = 0;
        Seconds due = 0;        // latest arrival of the stop's own window
        Seconds departure = 0;  // when the vehicle leaves the stop
        Seconds latest = 0;     // latest arrival keeping this and every later stop on time
        std::int64_t load = 0;  // on board when leaving the stop
    };

    // Driving seconds from `location` to the stop at `position`, or at the route's end to the end
    // depot (0 for an open route).
    Seconds legTo(const PdpRoutePlan& plan, int location, int position) const;

    int vehicle_ = -1;
    std::vector<Stop> stops_;
    Seconds travel_ = 0;
    Seconds endLimit_ = 0;  // latest route end the vehicle allows
};

// The timelines of every route of a plan, and the search over them. One object serves one plan: the
// first rebuild() works out which vehicles are alike, once, because a solve does not change its
// vehicles.
class PlanTimelines {
public:
    // Timelines of the plan's own routes.
    void rebuild(const PdpRoutePlan& plan);
    // Refreshes one route after it changed.
    void rebuildRoute(const PdpRoutePlan& plan, int vehicleIndex, const std::vector<int>& route);

    const RouteTimeline& of(int vehicleIndex) const {
        return timelines_[static_cast<std::size_t>(vehicleIndex)];
    }

    // The vehicles to offer a request to: `requiredVehicle` alone when it is 0 or more; else every
    // vehicle with a route and, among idle vehicles that are alike, only the first.
    void candidateVehicles(const PdpRoutePlan& plan, int requiredVehicle,
                           std::vector<int>& out) const;

    // The cheapest feasible insertion of `delivery` over every vehicle.
    RequestInsertion best(const PdpRoutePlan& plan, const Delivery& delivery,
                          Blinker& blinker) const;

private:
    std::vector<RouteTimeline> timelines_;
    // Vehicles of one class serve a request alike while idle.
    std::vector<int> vehicleClass_;
    int classCount_ = 0;
    mutable std::vector<char> idleClassSeen_;
    mutable std::vector<int> candidateScratch_;
};

// The units that the request operators move. The requests of a group (Delivery::groupIndex) ride
// one vehicle or all stay unassigned, so they are one unit, named by its first request, the leader.
// A request without a group is a unit of one.
//
// A request with a pinned stop cannot leave its route: it is a unit of one that stays, and the rest
// of its group is bound to its vehicle, as to the required vehicle of any request of the group.
class RequestGroups {
public:
    void build(const PdpRoutePlan& plan);

    // Whether some unit has more than one request.
    bool any() const { return any_; }
    int leaderOf(int deliveryIndex) const {
        return leader_[static_cast<std::size_t>(deliveryIndex)];
    }
    // The requests of a unit: start at its leader and follow nextOf() to -1.
    int nextOf(int deliveryIndex) const { return next_[static_cast<std::size_t>(deliveryIndex)]; }
    int sizeOf(int leader) const { return size_[static_cast<std::size_t>(leader)]; }
    // The one vehicle the request may ride (its own required vehicle, or its group's), -1 = any.
    int vehicleOf(int deliveryIndex) const {
        return vehicle_[static_cast<std::size_t>(deliveryIndex)];
    }
    // The vehicle that pins one of the request's stops, or -1.
    int pinnedOn(int deliveryIndex) const {
        return pinnedOn_[static_cast<std::size_t>(deliveryIndex)];
    }
    bool pinned(int deliveryIndex) const { return pinnedOn(deliveryIndex) >= 0; }
    // How many other requests its group has, pinned ones included (a unit leaves those out).
    int peersOf(int deliveryIndex) const { return peers_[static_cast<std::size_t>(deliveryIndex)]; }
    // The vehicle of a pinned request of the request's group, or -1.
    int groupPinnedOn(int deliveryIndex) const {
        return groupPinnedOn_[static_cast<std::size_t>(deliveryIndex)];
    }

private:
    std::vector<int> leader_;
    std::vector<int> next_;
    std::vector<int> size_;
    std::vector<int> vehicle_;
    std::vector<int> pinnedOn_;
    std::vector<int> peers_;
    std::vector<int> groupPinnedOn_;
    bool any_ = false;
};

// One request's place in a unit's plan. The slots are in the route with the earlier steps already
// in.
struct UnitStep {
    int delivery = -1;
    RequestInsertion slot;
};

// Finds room for several requests on one route: one after another in the given order, each at the
// cheapest slot pair once the ones before it are in. No other order is tried. One route scan per
// request, so it is for groups of a handful of requests.
class UnitPlanner {
public:
    // Plans `requests` onto `route`, whose timeline is `timeline`: appends one step per request to
    // `steps`, in the order to apply them, and gives the driving seconds they add in `addedTravel`.
    // Returns false, with `steps` as it was, when one of them has no slot.
    bool plan(const PdpRoutePlan& plan, const RouteTimeline& timeline,
              const std::vector<int>& route, const std::vector<int>& requests, Blinker& blinker,
              std::vector<UnitStep>& steps, Seconds& addedTravel);

private:
    std::vector<int> route_;
    RouteTimeline timeline_;
};

}  // namespace pdp

#endif  // PDP_MOVE_CUSTOM_REQUEST_INSERTION_HPP
