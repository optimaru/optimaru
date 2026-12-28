#ifndef VRP_HAVERSINE_HPP
#define VRP_HAVERSINE_HPP

#include "vrp/model/domain.hpp"

namespace vrp {

// Straight-line driving meters and seconds (at AVERAGE_SPEED_KMPH), for a plan that gives only
// coordinates.
class HaversineDrivingTimeCalculator {
public:
    static constexpr int AVERAGE_SPEED_KMPH = 50;
    static constexpr long EARTH_RADIUS_IN_M = 6371000;
    static constexpr long TWICE_EARTH_RADIUS_IN_M = 2 * EARTH_RADIUS_IN_M;

    static Meters calculateDistance(const Location& from, const Location& to);
    static Seconds calculateDrivingTime(const Location& from, const Location& to);

    // Gives the plan as many profiles as its longer matrix list holds (at least one) and fills
    // every empty matrix from the coordinates.
    static void fillMissingMatrices(VehicleRoutePlan& plan);

    static Seconds metersToDrivingSeconds(long meters);
};

}  // namespace vrp

#endif  // VRP_HAVERSINE_HPP
