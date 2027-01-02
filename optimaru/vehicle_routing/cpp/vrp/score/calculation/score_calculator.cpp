#include "vrp/score/calculation/score_calculator.hpp"

#include <cstddef>

#include "vrp/model/schedule.hpp"

namespace vrp {

void ScoreCalculator::updateShadowVariables(VehicleRoutePlan& plan) {
    for (Visit& visit : plan.visits) {
        visit.vehicleIndex = -1;
        visit.arrivalTime = NULL_TIME;
    }

    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        Vehicle& vehicle = plan.vehicles[v];
        vehicle.breakStartTimes.assign(vehicle.breaks.size(), NULL_TIME);
        vehicle.breakPositions.assign(vehicle.breaks.size(), -1);
        walkSchedule(
                plan, static_cast<int>(v), vehicle.visitIndices,
                [&](int visitIndex, Seconds arrival) {
                    Visit& visit = plan.visits[static_cast<std::size_t>(visitIndex)];
                    visit.vehicleIndex = static_cast<int>(v);
                    visit.arrivalTime = arrival;
                },
                [&](int breakIndex, Seconds start, int position) {
                    vehicle.breakStartTimes[static_cast<std::size_t>(breakIndex)] = start;
                    vehicle.breakPositions[static_cast<std::size_t>(breakIndex)] = position;
                });
    }
}

}  // namespace vrp
