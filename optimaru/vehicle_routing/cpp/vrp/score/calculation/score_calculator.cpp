#include "vrp/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cstdint>

#include "vrp/score/constraint/max_end_time_cost.hpp"
#include "vrp/score/constraint/travel_time_cost.hpp"
#include "vrp/score/constraint/unassigned_visits_cost.hpp"
#include "vrp/score/constraint/vehicle_capacity_cost.hpp"
#include "vrp/score/constraint/vehicle_max_end_time_cost.hpp"
#include "vrp/model/schedule.hpp"

namespace vrp {

namespace {

// The default weights of the components, integral here: every level is computed in int64.
constexpr auto kCapacityWeight = static_cast<std::int64_t>(VehicleCapacityCost::kDefaultWeight);
constexpr auto kTimeWindowWeight = static_cast<std::int64_t>(MaxEndTimeCost::kDefaultWeight);
constexpr auto kUnassignedWeight = static_cast<std::int64_t>(UnassignedVisitsCost::kDefaultWeight);
constexpr auto kTravelWeight = static_cast<std::int64_t>(TravelTimeCost::kDefaultWeight);
constexpr auto kVehicleEndWeight = static_cast<std::int64_t>(VehicleMaxEndTimeCost::kDefaultWeight);
static_assert(kCapacityWeight == VehicleCapacityCost::kDefaultWeight &&
                      kTimeWindowWeight == MaxEndTimeCost::kDefaultWeight &&
                      kUnassignedWeight == UnassignedVisitsCost::kDefaultWeight &&
                      kTravelWeight == TravelTimeCost::kDefaultWeight &&
                      kVehicleEndWeight == VehicleMaxEndTimeCost::kDefaultWeight,
              "the full recompute assumes integral default weights");
static_assert(VehicleCapacityCost::kDefaultLevel == optimaru::Level::Hard &&
                      MaxEndTimeCost::kDefaultLevel == optimaru::Level::Hard &&
                      VehicleMaxEndTimeCost::kDefaultLevel == optimaru::Level::Hard &&
                      UnassignedVisitsCost::kDefaultLevel == optimaru::Level::Medium &&
                      TravelTimeCost::kDefaultLevel == optimaru::Level::Soft,
              "the full recompute assumes the components' levels");

}  // namespace

std::int64_t ScoreCalculator::ceilToMinutes(Seconds seconds) {
    if (seconds <= 0) return 0;
    return (seconds + 59) / 60;
}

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

Score ScoreCalculator::score(VehicleRoutePlan& plan) {
    updateShadowVariables(plan);

    Score score;

    for (const Vehicle& vehicle : plan.vehicles) {
        // int64: the demands of three visits can pass the range of an int.
        std::int64_t totalDemand = 0;
        for (int visitIdx : vehicle.visitIndices) {
            totalDemand += plan.visits[visitIdx].demand;
        }
        if (totalDemand > vehicle.capacity) {
            score.hard -= kCapacityWeight * (totalDemand - vehicle.capacity);
        }
    }

    // Measured from the arrival, rounded up to whole minutes.
    for (const Visit& visit : plan.visits) {
        if (visit.vehicleIndex < 0) continue;  // unassigned: no arrival time
        Seconds serviceFinished = visit.arrivalTime + visit.serviceDuration;
        if (serviceFinished > visit.maxEndTime) {
            score.hard -= kTimeWindowWeight * ceilToMinutes(serviceFinished - visit.maxEndTime);
        }
    }

    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        const Vehicle& vehicle = plan.vehicles[v];
        if (vehicle.maxEndTime <= 0) continue;
        const Seconds end = walkSchedule(
                                    plan, static_cast<int>(v), vehicle.visitIndices,
                                    [](int, Seconds) {}, [](int, Seconds, int) {})
                                    .end;
        if (end > vehicle.maxEndTime) score.hard -= kVehicleEndWeight * (end - vehicle.maxEndTime);
    }

    for (const Visit& visit : plan.visits) {
        if (visit.vehicleIndex < 0) {
            score.medium -= kUnassignedWeight * visit.unassignedPenalty();
        }
    }

    for (const Vehicle& vehicle : plan.vehicles) {
        if (vehicle.visitIndices.empty()) continue;
        const Matrix& drive = plan.durationsOf(vehicle);
        Seconds total = 0;
        int prevLocation = vehicle.startLocationIndex;
        for (int visitIdx : vehicle.visitIndices) {
            int loc = plan.visits[visitIdx].locationIndex;
            total += drive[prevLocation][loc];
            prevLocation = loc;
        }
        total += vehicle.endLeg(drive, prevLocation);
        score.soft -= kTravelWeight * total;
    }

    plan.score = score;
    return score;
}

}  // namespace vrp
