#ifndef VRP_MODEL_NEARBY_HPP
#define VRP_MODEL_NEARBY_HPP

#include <algorithm>

#include "vrp/model/domain.hpp"

namespace vrp {

// What the nearby lists read of a visit's time windows: its first window's
// start, the latest start of service its last window's end allows, and the
// service duration. A visit with several windows counts as open from the first
// to the last (minStartTime, maxEndTime), so one with a morning and an
// afternoon window is open all day here.
struct NearbyWindow {
    double open = 0.0;
    double latestStart = 0.0;
    double service = 0.0;

    static NearbyWindow of(const Visit& visit) {
        return {static_cast<double>(visit.minStartTime),
                static_cast<double>(visit.maxEndTime - visit.serviceDuration),
                static_cast<double>(visit.serviceDuration)};
    }
};

// How near `to` is to `from` for the nearby lists when time windows count
// (Vidal, Crainic, Gendreau & Prins 2013, "A hybrid genetic algorithm with
// adaptive diversity management for a large class of vehicle routing problems
// with time-windows"): the driving time, plus `waitWeight` times the least wait
// at `to` after serving `from` as late as it allows, plus `lateWeight` times the
// least lateness at `to` after serving `from` as early as it allows. Two visits
// close on the map but at opposite ends of the day are then far apart. With both
// weights 0 it is the driving time. The weights are taken as given: the caller
// keeps them at 0 or above.
inline double timeWindowProximity(const NearbyWindow& from, const NearbyWindow& to, double travel,
                                  double waitWeight, double lateWeight) {
    const double wait = std::max(0.0, to.open - from.latestStart - from.service - travel);
    const double late = std::max(0.0, from.open + from.service + travel - to.latestStart);
    return travel + waitWeight * wait + lateWeight * late;
}

// The nearer of both directions: what a visit's nearby list ranks by.
inline double timeWindowProximityEitherWay(const NearbyWindow& a, const NearbyWindow& b,
                                           double travelAB, double travelBA, double waitWeight,
                                           double lateWeight) {
    return std::min(timeWindowProximity(a, b, travelAB, waitWeight, lateWeight),
                    timeWindowProximity(b, a, travelBA, waitWeight, lateWeight));
}

}  // namespace vrp

#endif  // VRP_MODEL_NEARBY_HPP
