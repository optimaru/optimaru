// An independent scorer for the C++ tests of the pickup-and-delivery use case.
#ifndef PDP_TEST_REFERENCE_HPP
#define PDP_TEST_REFERENCE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "pdp/model/domain.hpp"

namespace pdp_reference {

// The default score of a plan that uses only capacities, windows and driving times, written out
// without a component: load over capacity after each stop, late minutes rounded up per stop and
// 1000 per request that is half routed, on two vehicles or dropped off before its pickup, on hard;
// the service minutes of the unassigned requests, at least 1 each, on medium; the driving seconds
// on soft.
inline pdp::Score score(const pdp::PdpRoutePlan& plan) {
    using pdp::Seconds;
    pdp::Score score;
    std::vector<int> route(plan.nodes.size(), -1);  // per stop: its vehicle and place on the route
    std::vector<std::size_t> place(plan.nodes.size(), 0);
    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        const pdp::Vehicle& vehicle = plan.vehicles[v];
        const pdp::Matrix& drive = plan.durationsOf(vehicle);
        std::int64_t load = 0;
        Seconds time = vehicle.departureTime;
        int location = vehicle.startLocationIndex;
        for (std::size_t p = 0; p < vehicle.nodeIndices.size(); ++p) {
            const std::size_t index = static_cast<std::size_t>(vehicle.nodeIndices[p]);
            const pdp::Node& node = plan.nodes[index];
            route[index] = static_cast<int>(v);
            place[index] = p;
            const int demand = plan.deliveries[static_cast<std::size_t>(node.deliveryIndex)].demand;
            load += node.pickup ? demand : -demand;
            score.hard -= std::max<std::int64_t>(0, load - vehicle.capacity);
            const Seconds leg = drive[location][node.locationIndex];
            const Seconds late = time + leg + node.serviceDuration - node.maxEndTime;
            if (late > 0) score.hard -= (late + 59) / 60;
            score.soft -= leg;
            time = std::max(time + leg, node.minStartTime) + node.serviceDuration;
            location = node.locationIndex;
        }
        if (!vehicle.nodeIndices.empty()) score.soft -= vehicle.endLeg(drive, location);
    }
    for (const pdp::Delivery& delivery : plan.deliveries) {
        const auto pickup = static_cast<std::size_t>(delivery.pickupNodeIndex);
        const auto dropoff = static_cast<std::size_t>(delivery.dropoffNodeIndex);
        if (route[pickup] < 0 && route[dropoff] < 0) {
            const Seconds service =
                    plan.nodes[pickup].serviceDuration + plan.nodes[dropoff].serviceDuration;
            score.medium -= std::max<Seconds>(1, service / 60);
        } else if (route[pickup] != route[dropoff] || place[pickup] > place[dropoff]) {
            score.hard -= 1000;
        }
    }
    return score;
}

}  // namespace pdp_reference

#endif  // PDP_TEST_REFERENCE_HPP
