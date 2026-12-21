#ifndef VRP_MODEL_SCHEDULE_HPP
#define VRP_MODEL_SCHEDULE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "vrp/model/domain.hpp"

namespace vrp {

// ---------------------------------------------------------------------------
// The schedule of one route
// ---------------------------------------------------------------------------
// Every path that times a route walks it here: the reported arrival times
// (ScoreCalculator::updateShadowVariables), the constraint components
// (walkRoute and routeMetrics in vrp/score/constraint/common.hpp) and
// vehicleBreakCost. One rule, so they cannot drift.
//
//   arrival      = previous departure + drivingTime(previous -> this)
//   startService = Visit::serviceStart(arrival)   (the next open window)
//   departure    = startService + serviceDuration
//
// Breaks (Vehicle::breaks) are taken in their order, each on one leg of the
// route: the leg from the start depot or a visit to the next visit, or the
// closing leg (to the end depot, or the end of an open route). On a leg, a
// break that is next in line is taken
//
//   1. while waiting at the next visit, when it fits there whole: it starts at
//      max(arrival, earliestStart) <= latestStart and ends no later than the
//      service would start anyway, so nothing moves;
//   2. not at all yet, when it can still start in its window after the next
//      visit: max(departure from that visit, earliestStart) <= latestStart;
//   3. otherwise before driving the leg: it starts at max(departure,
//      earliestStart), waiting for earliestStart if need be, and the leg's
//      arrival moves back by the wait and the break.
//
// On the closing leg, a break whose earliestStart comes before the route
// would end is taken before driving it; one whose earliestStart is at or past
// that end is not taken at all (the shift is over), nor is any break of an
// idle vehicle. A break that starts after its latestStart is what
// vehicleBreakCost charges: the route reached the leg too late (a departure
// past the window, or an earlier break that pushed it out). After a break
// taken while waiting, the breaks behind it wait for a later leg.
//
// A vehicle without breaks, on a plan whose visits have one window each
// (VehicleRoutePlan::oneWindowEach), takes the plain walk: one test per route.

// What walkSchedule returns: the route's driving seconds (start depot through
// the end depot when it has one) and when it ends (the departure from its
// last visit, plus the breaks taken on the closing leg and the leg to the end
// depot when there is one; the departure time for an empty route).
struct RouteSchedule {
    Seconds driving = 0;
    Seconds end = 0;
};

// Walks `members` as vehicle `vehicleIndex`'s route. Calls onVisit(visitIndex,
// arrival) for each visit in order and onBreak(breakIndex, start, position)
// for each break taken, where position is how many visits come before it.
template <typename OnVisit, typename OnBreak>
inline RouteSchedule walkSchedule(const VehicleRoutePlan& plan, int vehicleIndex,
                                  const std::vector<int>& members, OnVisit&& onVisit,
                                  OnBreak&& onBreak) {
    const Vehicle& vehicle = plan.vehicles[static_cast<std::size_t>(vehicleIndex)];
    RouteSchedule schedule{0, vehicle.departureTime};
    if (members.empty()) return schedule;
    const Matrix& drive = plan.durationsOf(vehicle);
    Seconds departure = vehicle.departureTime;
    int previousLocation = vehicle.startLocationIndex;

    if (vehicle.breaks.empty() && plan.oneWindowEach) {
        for (int visitIndex : members) {
            const Visit& visit = plan.visits[static_cast<std::size_t>(visitIndex)];
            const Seconds leg = drive[static_cast<std::size_t>(previousLocation)]
                                     [static_cast<std::size_t>(visit.locationIndex)];
            const Seconds arrival = departure + leg;
            schedule.driving += leg;
            onVisit(visitIndex, arrival);
            departure = std::max(arrival, visit.minStartTime) + visit.serviceDuration;
            previousLocation = visit.locationIndex;
        }
        const Seconds endLeg = vehicle.endLeg(drive, previousLocation);
        schedule.driving += endLeg;
        schedule.end = departure + endLeg;
        return schedule;
    }

    const std::vector<Break>& breaks = vehicle.breaks;
    std::size_t next = 0;  // the first break not taken yet
    int position = 0;
    for (int visitIndex : members) {
        const Visit& visit = plan.visits[static_cast<std::size_t>(visitIndex)];
        const Seconds leg = drive[static_cast<std::size_t>(previousLocation)]
                                 [static_cast<std::size_t>(visit.locationIndex)];
        Seconds waitFrom = departure + leg;  // a break taken while waiting here starts no earlier
        bool waited = false;
        while (next < breaks.size()) {
            const Break& pause = breaks[next];
            const Seconds start = visit.serviceStart(departure + leg);
            // 1. While waiting at the visit, when it fits there whole.
            const Seconds waitStart = std::max(waitFrom, pause.earliestStart);
            if (waitStart <= pause.latestStart && waitStart + pause.duration <= start) {
                onBreak(static_cast<int>(next), waitStart, position);
                waitFrom = waitStart + pause.duration;
                waited = true;
                ++next;
                continue;
            }
            if (waited) break;  // later breaks wait for a later leg
            // 2. After the visit, when it still starts in its window there.
            if (std::max(start + visit.serviceDuration, pause.earliestStart) <= pause.latestStart)
                break;
            // 3. Before driving the leg.
            const Seconds breakStart = std::max(departure, pause.earliestStart);
            onBreak(static_cast<int>(next), breakStart, position);
            departure = breakStart + pause.duration;
            waitFrom = departure + leg;
            ++next;
        }
        const Seconds arrival = departure + leg;
        schedule.driving += leg;
        onVisit(visitIndex, arrival);
        departure = visit.serviceStart(arrival) + visit.serviceDuration;
        previousLocation = visit.locationIndex;
        ++position;
    }
    const Seconds endLeg = vehicle.endLeg(drive, previousLocation);
    for (; next < breaks.size(); ++next) {
        const Break& pause = breaks[next];
        if (pause.earliestStart >= departure + endLeg) break;
        const Seconds breakStart = std::max(departure, pause.earliestStart);
        onBreak(static_cast<int>(next), breakStart, position);
        departure = breakStart + pause.duration;
    }
    schedule.driving += endLeg;
    schedule.end = departure + endLeg;
    return schedule;
}

// The minutes, rounded up, by which a route's breaks start after their
// latestStart, summed: vehicleBreakCost's raw cost of one route.
inline std::int64_t lateBreakMinutes(const VehicleRoutePlan& plan, int vehicleIndex,
                                     const std::vector<int>& members) {
    const std::vector<Break>& breaks = plan.vehicles[static_cast<std::size_t>(vehicleIndex)].breaks;
    if (breaks.empty() || members.empty()) return 0;
    std::int64_t late = 0;
    walkSchedule(
            plan, vehicleIndex, members, [](int, Seconds) {},
            [&](int breakIndex, Seconds start, int) {
                const Seconds over =
                        start - breaks[static_cast<std::size_t>(breakIndex)].latestStart;
                if (over > 0) late += (over + 59) / 60;
            });
    return late;
}

}  // namespace vrp

#endif  // VRP_MODEL_SCHEDULE_HPP
