#ifndef VRP_DEMO_DATA_HPP
#define VRP_DEMO_DATA_HPP

#include <cstdint>

#include "vrp/model/domain.hpp"

namespace vrp {

// Seconds from midnight: "07:30" = hourMinute(7, 30).
inline Seconds hourMinute(int hour, int minute) {
    return static_cast<Seconds>(hour) * 3600 + static_cast<Seconds>(minute) * 60;
}

// Adds a location to the plan and returns its index.
int addLocation(VehicleRoutePlan& plan, double latitude, double longitude);

// Three locations in Brno for the tests, with driving times of 843, 639 and 941 seconds.
VehicleRoutePlan buildFixturePlan();

// A random instance around Firenze, for the demo and the benchmarks.
VehicleRoutePlan buildRandomInstance(int visitCount, int vehicleCount, std::uint64_t seed);

}  // namespace vrp

#endif  // VRP_DEMO_DATA_HPP
