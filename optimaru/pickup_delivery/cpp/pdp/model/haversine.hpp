#ifndef PDP_HAVERSINE_HPP
#define PDP_HAVERSINE_HPP

#include "pdp/model/domain.hpp"

namespace pdp {

// Straight-line driving meters and seconds (at a fixed average speed), for a plan that gives only
// coordinates. A copy of vehicle routing's, so that the use cases build independently.
class HaversineDrivingTimeCalculator {
public:
    static constexpr int AVERAGE_SPEED_KMPH = 50;
    static constexpr long EARTH_RADIUS_IN_M = 6371000;
    static constexpr long TWICE_EARTH_RADIUS_IN_M = 2 * EARTH_RADIUS_IN_M;

    static Meters calculateDistance(const Location& from, const Location& to);
    static Seconds calculateDrivingTime(const Location& from, const Location& to);

    // Gives the plan as many profiles as its longer matrix list holds (at least one) and fills
    // every empty matrix from the coordinates.
    static void fillMissingMatrices(PdpRoutePlan& plan);

    static Seconds metersToDrivingSeconds(long meters);
};

}  // namespace pdp

#endif  // PDP_HAVERSINE_HPP
