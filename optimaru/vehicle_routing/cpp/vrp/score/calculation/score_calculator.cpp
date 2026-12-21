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

// The reference full recompute of the default assembly's core constraints,
// so it reads the same constants the components carry. Integral, so every level is computed
// in int64 (the medium weight is in medium units; toEngineScore folds it).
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
    // Reset all visits to unassigned (no vehicle, no arrival time).
    for (Visit& visit : plan.visits) {
        visit.vehicleIndex = -1;
        visit.arrivalTime = NULL_TIME;
    }

    // Walk each route, propagating arrival times along the chain (walkSchedule
    // in vrp/model/schedule.hpp: windows and breaks):
    //   arrival        = previousDeparture + drivingTime(prevLoc -> loc)
    //   startService   = Visit::serviceStart(arrival)
    //   departure      = startService + serviceDuration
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

    // --- Hard: vehicleCapacityCost ---
    // penalize (totalDemand - capacity) when a vehicle is overloaded.
    for (const Vehicle& vehicle : plan.vehicles) {
        // int64, like every other path that sums a route's demand: three
        // visits of 10^9 each are past what an int holds.
        std::int64_t totalDemand = 0;
        for (int visitIdx : vehicle.visitIndices) {
            totalDemand += plan.visits[visitIdx].demand;
        }
        if (totalDemand > vehicle.capacity) {
            score.hard -= kCapacityWeight * (totalDemand - vehicle.capacity);
        }
    }

    // --- Hard: maxEndTimeCost ---
    // A visit is late when arrivalTime + serviceDuration is after maxEndTime;
    // penalize by the overshoot rounded up to whole minutes. (Measured
    // from arrivalTime, not the start of service.)
    for (const Visit& visit : plan.visits) {
        if (visit.vehicleIndex < 0) continue;  // unassigned: no arrival time
        Seconds serviceFinished = visit.arrivalTime + visit.serviceDuration;
        if (serviceFinished > visit.maxEndTime) {
            score.hard -= kTimeWindowWeight * ceilToMinutes(serviceFinished - visit.maxEndTime);
        }
    }

    // --- Hard: vehicleMaxEndTimeCost ---
    // A vehicle with a deadline (maxEndTime > 0) is charged the seconds its
    // route ends after it: the departure from its last visit plus the leg to
    // the end depot (RouteSchedule::end), or its departure time when idle.
    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        const Vehicle& vehicle = plan.vehicles[v];
        if (vehicle.maxEndTime <= 0) continue;
        const Seconds end = walkSchedule(
                                    plan, static_cast<int>(v), vehicle.visitIndices,
                                    [](int, Seconds) {}, [](int, Seconds, int) {})
                                    .end;
        if (end > vehicle.maxEndTime) score.hard -= kVehicleEndWeight * (end - vehicle.maxEndTime);
    }

    // --- Medium: unassignedVisitsCost ---
    // penalize each unassigned visit by its unassigned penalty (by default
    // its service duration in minutes -- see Visit::unassignedPenalty), in
    // medium units: toEngineScore folds them into soft x 10^9.
    for (const Visit& visit : plan.visits) {
        if (visit.vehicleIndex < 0) {
            score.medium -= kUnassignedWeight * visit.unassignedPenalty();
        }
    }

    // --- Soft: travelTimeCost ---
    // penalize each vehicle's total driving time: start depot -> visits...,
    // plus the leg to the end depot when the route has one.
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
