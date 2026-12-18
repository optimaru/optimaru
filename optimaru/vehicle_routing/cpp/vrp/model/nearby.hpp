#ifndef VRP_MODEL_NEARBY_HPP
#define VRP_MODEL_NEARBY_HPP

#include <algorithm>

#include "vrp/model/domain.hpp"

namespace vrp {

// How near `to` is to `from` for the nearby lists when time windows count
// (Vidal, Crainic, Gendreau & Prins 2013, "A hybrid genetic algorithm with
// adaptive diversity management for a large class of vehicle routing problems
// with time-windows"): the driving time, plus `waitWeight` times the least wait
// at `to` after serving `from` as late as it allows, plus `lateWeight` times the
// least lateness at `to` after serving `from` as early as it allows. Two visits
// close on the map but at opposite ends of the day are then far apart. A visit
// with several windows counts from its first window's start to its last
// window's end (minStartTime, maxEndTime). With both weights 0 it is the
// driving time.
inline double timeWindowProximity(const Visit& from, const Visit& to, double travel,
                                  double waitWeight, double lateWeight) {
    const double fromService = static_cast<double>(from.serviceDuration);
    const double fromLatestStart = static_cast<double>(from.maxEndTime) - fromService;
    const double toLatestStart = static_cast<double>(to.maxEndTime - to.serviceDuration);
    const double wait = std::max(
            0.0, static_cast<double>(to.minStartTime) - fromLatestStart - fromService - travel);
    const double late = std::max(
            0.0, static_cast<double>(from.minStartTime) + fromService + travel - toLatestStart);
    return travel + waitWeight * wait + lateWeight * late;
}

}  // namespace vrp

#endif  // VRP_MODEL_NEARBY_HPP
