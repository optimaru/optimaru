#ifndef VRP_MODEL_NEARBY_HPP
#define VRP_MODEL_NEARBY_HPP

#include <algorithm>

#include "vrp/model/domain.hpp"

namespace vrp {

// What the nearby lists read of a visit's time windows. A visit with several windows counts as open
// from the first start to the last end.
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

// Driving time + waitWeight * the least wait at `to` (leaving `from` as late as it allows) +
// lateWeight * the least lateness at `to` (leaving `from` as early as it allows), after Vidal,
// Crainic, Gendreau & Prins 2013, "A hybrid genetic algorithm with adaptive diversity management
// for a large class of vehicle routing problems with time-windows". Weights must be >= 0.
inline double timeWindowProximity(const NearbyWindow& from, const NearbyWindow& to, double travel,
                                  double waitWeight, double lateWeight) {
    const double wait = std::max(0.0, to.open - from.latestStart - from.service - travel);
    const double late = std::max(0.0, from.open + from.service + travel - to.latestStart);
    return travel + waitWeight * wait + lateWeight * late;
}

// The nearer of both directions.
inline double timeWindowProximityEitherWay(const NearbyWindow& a, const NearbyWindow& b,
                                           double travelAB, double travelBA, double waitWeight,
                                           double lateWeight) {
    return std::min(timeWindowProximity(a, b, travelAB, waitWeight, lateWeight),
                    timeWindowProximity(b, a, travelBA, waitWeight, lateWeight));
}

}  // namespace vrp

#endif  // VRP_MODEL_NEARBY_HPP
