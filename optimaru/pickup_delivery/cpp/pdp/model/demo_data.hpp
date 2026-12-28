#ifndef PDP_DEMO_DATA_HPP
#define PDP_DEMO_DATA_HPP

#include <cstdint>

#include "pdp/model/domain.hpp"

namespace pdp {

inline Seconds hourMinute(int hour, int minute) {
    return static_cast<Seconds>(hour) * 3600 + static_cast<Seconds>(minute) * 60;
}

int addLocation(PdpRoutePlan& plan, double latitude, double longitude);

// A random instance around Firenze. Both stops of a request share a time window, wide enough to be
// solvable and tight enough that the order matters.
PdpRoutePlan buildRandomInstance(int requestCount, int vehicleCount, std::uint64_t seed);

}  // namespace pdp

#endif  // PDP_DEMO_DATA_HPP
