#ifndef VRP_MOVE_CUSTOM_VISIT_INSERTION_HPP
#define VRP_MOVE_CUSTOM_VISIT_INSERTION_HPP

#include <cstdint>
#include <limits>
#include <vector>

#include "vrp/model/domain.hpp"

namespace vrp {

// Where a visit goes into a route, judged from the plan only: Vehicle::capacity, the time windows,
// and the limits maxEndTime, maxRouteDuration, maxTravelTime and maxStops. The feasible slot with
// the least added driving wins. A RouteTimeline makes one slot O(1). The group operators and the
// construction of groups (group_moves.hpp) use it; the objective then judges the real score.
//
// Read only roughly: a visit with several windows (slots are judged from the first start to the
// last end), breaks and the extra capacity dimensions. Not read at all: everything else a plan may
// score.
//
// On a plan with VehicleRoutePlan::loadProfiles the load on every leg is checked, as
// vehicleCapacityCost does. A visit loaded at the depot adds its demand to every leg of its trip up
// to it, one picked up on the route to the legs from there, a backhaul to every leg from it to the
// end of its trip. With Vehicle::backhaulsLast a backhaul goes only behind the deliveries of its
// trip. A reload stop is placed on its schedule alone and does not count toward maxStops.

struct VisitInsertion {
    int vehicle = -1;
    // The visit goes in front of the stop now at this position, or behind the last one.
    int position = -1;
    Seconds addedTravel = std::numeric_limits<Seconds>::max();

    bool found() const { return vehicle >= 0; }
};

class RouteTimeline {
public:
    // Recomputes the timeline of `route`, any visit sequence, driven by `vehicleIndex`.
    void rebuild(const VehicleRoutePlan& plan, int vehicleIndex, const std::vector<int>& route);

    // Tries the slots `first` .. `last` (clamped to 0 .. size()) and keeps the cheapest feasible
    // one in `best`; a slot replaces `best` only when it is strictly cheaper.
    void improve(const VehicleRoutePlan& plan, const Visit& visit, int first, int last,
                 VisitInsertion& best) const;

    int size() const { return static_cast<int>(stops_.size()); }
    int vehicle() const { return vehicle_; }
    // Driving seconds, the leg to the end depot included.
    Seconds travel() const { return travel_; }

private:
    // The load profile (onBoard_, peak_, tripStart_, reloads_), on a plan with load profiles.
    void rebuildLoads(const VehicleRoutePlan& plan, const std::vector<int>& route);

    struct Stop {
        int visit = -1;
        int location = -1;
        Seconds minStart = 0;
        Seconds service = 0;
        Seconds due = 0;        // latest arrival of the stop's own window
        Seconds departure = 0;  // when the vehicle leaves the stop
        Seconds latest = 0;     // latest arrival keeping this and every later stop on time
    };

    int vehicle_ = -1;
    std::vector<Stop> stops_;
    Seconds travel_ = 0;
    Seconds endLimit_ = 0;     // latest route end the vehicle allows
    std::int64_t demand_ = 0;  // of the visits on the route
    int stopsCounted_ = 0;     // the stops Vehicle::maxStops counts: reload stops are not
    // On a plan with load profiles: the load on the leg into each stop and after the last one
    // (size() + 1 entries), and the largest of them; per slot, the first leg of its trip; whether
    // the route has a reload stop.
    std::vector<std::int64_t> onBoard_;
    std::int64_t peak_ = 0;
    std::vector<int> tripStart_;
    bool reloads_ = false;
    // Per slot: the most on board from the leg into it to the end of its trip (a backhaul placed
    // there adds its load to it). With backhaulsLast also: whether a backhaul comes before the slot
    // in its trip, and whether a delivery of a depot load comes at or after it.
    std::vector<std::int64_t> restOfTrip_;
    std::vector<char> backhaulBefore_;
    std::vector<char> deliveryFrom_;
    bool backhaulsLast_ = false;
    // The place of each visit on the route, valid while its stamp is the current epoch.
    std::vector<int> position_;
    std::vector<std::uint64_t> stamp_;
    std::uint64_t epoch_ = 0;
};

// Which visits travel together. A unit is a group, or a visit without one, and is named by its
// first visit, the leader. It lists its visits in the order they are put back in, which respects
// Visit::afterVisitIndices.
class VisitGroups {
public:
    // The plan has passed checkVisitGroups (solver.cpp).
    void build(const VehicleRoutePlan& plan);

    // Whether some unit has more than one visit.
    bool any() const { return !groups_.empty(); }
    // The leaders of the units with more than one visit.
    const std::vector<int>& groups() const { return groups_; }
    int leaderOf(int visitIndex) const { return leader_[static_cast<std::size_t>(visitIndex)]; }
    // The visits of a unit: start at its leader and follow nextOf() to -1.
    int nextOf(int visitIndex) const { return next_[static_cast<std::size_t>(visitIndex)]; }
    int sizeOf(int leader) const { return size_[static_cast<std::size_t>(leader)]; }
    // The visits that must be served after this one.
    const std::vector<int>& followersOf(int visitIndex) const {
        return followers_[static_cast<std::size_t>(visitIndex)];
    }

private:
    std::vector<int> leader_;
    std::vector<int> next_;
    std::vector<int> size_;
    std::vector<int> groups_;
    std::vector<std::vector<int>> followers_;
};

// One visit's place in a unit's plan. The slot refers to the route with the earlier steps applied.
struct UnitStep {
    int visit = -1;
    VisitInsertion slot;
};

// Finds room for several visits on one route: one after another in the given order, each at the
// cheapest slot left, behind the visits it comes after and in front of those that come after it.
// Costs one walk of the route per visit, so it is for small groups.
class UnitPlanner {
public:
    // Plans `visits` onto `route` with its `timeline`. `visits` must respect afterVisitIndices.
    // Appends one step per visit to `steps`, in the order to apply them, and writes the driving
    // seconds they add to `addedTravel`. Returns false, with `steps` unchanged, when a visit has no
    // slot.
    bool plan(const VehicleRoutePlan& plan, const VisitGroups& groups,
              const RouteTimeline& timeline, const std::vector<int>& route,
              const std::vector<int>& visits, std::vector<UnitStep>& steps, Seconds& addedTravel);

private:
    std::vector<int> route_;
    RouteTimeline timeline_;
    // The place of each visit on the working route, valid while its stamp is the current epoch.
    std::vector<int> position_;
    std::vector<std::uint64_t> stamp_;
    std::uint64_t epoch_ = 0;
};

}  // namespace vrp

#endif  // VRP_MOVE_CUSTOM_VISIT_INSERTION_HPP
