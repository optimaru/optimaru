// An independent scorer for the C++ tests of the vehicle-routing use case.
#ifndef VRP_TEST_REFERENCE_HPP
#define VRP_TEST_REFERENCE_HPP

#include <cstdint>

#include "vrp/model/domain.hpp"
#include "vrp/model/schedule.hpp"
#include "vrp/score/calculation/score_calculator.hpp"

namespace vrp_reference {

// The default score of a plan that uses only capacities, windows, vehicle end times and driving
// times, written out without a component: load over capacity, late minutes rounded up per visit and
// seconds after Vehicle::maxEndTime on hard, the penalty minutes of the unassigned visits on
// medium, the driving seconds on soft. Each at weight 1.
inline vrp::Score score(vrp::VehicleRoutePlan plan) {
    using vrp::Seconds;
    vrp::ScoreCalculator::updateShadowVariables(plan);
    vrp::Score score;
    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        const vrp::Vehicle& vehicle = plan.vehicles[v];
        const vrp::Matrix& drive = plan.durationsOf(vehicle);
        std::int64_t load = 0;
        int location = vehicle.startLocationIndex;
        for (int index : vehicle.visitIndices) {
            const vrp::Visit& visit = plan.visits[static_cast<std::size_t>(index)];
            load += visit.demand;
            score.soft -= drive[location][visit.locationIndex];
            location = visit.locationIndex;
        }
        if (!vehicle.visitIndices.empty()) score.soft -= vehicle.endLeg(drive, location);
        if (load > vehicle.capacity) score.hard -= load - vehicle.capacity;
        if (vehicle.maxEndTime > 0) {
            const Seconds end = vrp::walkSchedule(
                                        plan, static_cast<int>(v), vehicle.visitIndices,
                                        [](int, Seconds) {}, [](int, Seconds, int) {})
                                        .end;
            if (end > vehicle.maxEndTime) score.hard -= end - vehicle.maxEndTime;
        }
    }
    for (const vrp::Visit& visit : plan.visits) {
        if (visit.vehicleIndex < 0) {
            score.medium -= visit.unassignedPenalty();
            continue;
        }
        const Seconds late = visit.arrivalTime + visit.serviceDuration - visit.maxEndTime;
        if (late > 0) score.hard -= (late + 59) / 60;
    }
    return score;
}

}  // namespace vrp_reference

#endif  // VRP_TEST_REFERENCE_HPP
