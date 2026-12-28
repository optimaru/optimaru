#ifndef VRP_MODEL_SCHEDULE_HPP
#define VRP_MODEL_SCHEDULE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "vrp/model/domain.hpp"

namespace vrp {

// The schedule of one route. Everything that times a route uses this walk: the reported arrival
// times, the constraint components and vehicleBreakCost.
//
//   arrival      = previous departure + drivingTime(previous -> this)
//   startService = Visit::serviceStart(arrival)   (the next open window)
//   departure    = startService + serviceDuration
//
// Breaks (Vehicle::breaks) are taken in their order, each on one leg: to the next visit, or the
// closing leg (to the end depot, or the end of an open route). The next break in line is taken
//
//   1. while waiting at the next visit, when it fits there whole: it starts at
//      max(arrival, earliestStart) <= latestStart and ends by the start of the
//      service, so nothing moves. The breaks behind it that do not fit in the
//      same wait are left for a later leg;
//   2. later, when it can still start in its window after the next visit:
//      max(departure from that visit, earliestStart) <= latestStart;
//   3. otherwise before driving the leg: it starts at max(departure,
//      earliestStart) and delays the arrival.
//
// On the closing leg, a break whose earliestStart is before the route's end is taken before
// driving; any other is not taken, and neither is a break of an idle vehicle. vehicleBreakCost
// charges a break that starts after its latestStart.

// A route's driving seconds (through the end depot when it has one) and its end: the arrival at the
// end depot, or the departure from the last visit of an open route, breaks on the closing leg
// included. The departure time for an empty route.
struct RouteSchedule {
    Seconds driving = 0;
    Seconds end = 0;
};

// Walks `members` as vehicle `vehicleIndex`'s route. Calls onVisit(visitIndex, arrival) per visit
// and onBreak(breakIndex, start, position) per break taken, with `position` visits before it.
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
            // 1. While waiting at the visit.
            const Seconds waitStart = std::max(waitFrom, pause.earliestStart);
            if (waitStart <= pause.latestStart && waitStart + pause.duration <= start) {
                onBreak(static_cast<int>(next), waitStart, position);
                waitFrom = waitStart + pause.duration;
                waited = true;
                ++next;
                continue;
            }
            if (waited) break;  // later breaks wait for a later leg
            // 2. After the visit.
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

// The raw vehicleBreakCost of one route: the minutes, rounded up, by which its breaks start after
// their latestStart, summed.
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
