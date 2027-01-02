#include "pdp/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cstdint>

namespace pdp {

void ScoreCalculator::updateShadowVariables(PdpRoutePlan& plan) {
    for (Node& node : plan.nodes) {
        node.vehicleIndex = -1;
        node.arrivalTime = NULL_TIME;
    }

    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        const Vehicle& vehicle = plan.vehicles[v];
        Seconds previousDeparture = vehicle.departureTime;
        int previousLocation = vehicle.startLocationIndex;

        for (int nodeIndex : vehicle.nodeIndices) {
            Node& node = plan.nodes[static_cast<std::size_t>(nodeIndex)];
            node.vehicleIndex = static_cast<int>(v);

            const Seconds arrival = previousDeparture +
                                    plan.drivingTime(vehicle, previousLocation, node.locationIndex);
            node.arrivalTime = arrival;

            previousDeparture = std::max(arrival, node.minStartTime) + node.serviceDuration;
            previousLocation = node.locationIndex;
        }
    }
}

}  // namespace pdp
