// The independent recompute of a pickup and delivery plan, for the C++ tests. Only the core
// constraints: capacities, time windows, whole requests, unassigned requests and driving times.
#ifndef PDP_REFERENCE_HPP
#define PDP_REFERENCE_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

#include "pdp/model/domain.hpp"
#include "pdp/score/calculation/score_calculator.hpp"
#include "pdp/score/constraint/max_end_time_cost.hpp"
#include "pdp/score/constraint/paired_request_cost.hpp"
#include "pdp/score/constraint/pickup_before_dropoff_cost.hpp"
#include "pdp/score/constraint/same_vehicle_cost.hpp"
#include "pdp/score/constraint/travel_time_cost.hpp"
#include "pdp/score/constraint/unassigned_requests_cost.hpp"
#include "pdp/score/constraint/vehicle_capacity_cost.hpp"

namespace pdp::reference {

// The default weights of the components, integral here: every level is computed in int64.
inline constexpr auto kCapacityWeight =
        static_cast<std::int64_t>(VehicleCapacityCost::kDefaultWeight);
inline constexpr auto kTimeWindowWeight = static_cast<std::int64_t>(MaxEndTimeCost::kDefaultWeight);
inline constexpr auto kPairedWeight = static_cast<std::int64_t>(PairedRequestCost::kDefaultWeight);
inline constexpr auto kSameVehicleWeight =
        static_cast<std::int64_t>(SameVehicleCost::kDefaultWeight);
inline constexpr auto kPrecedenceWeight =
        static_cast<std::int64_t>(PickupBeforeDropoffCost::kDefaultWeight);
inline constexpr auto kUnassignedWeight =
        static_cast<std::int64_t>(UnassignedRequestsCost::kDefaultWeight);
inline constexpr auto kTravelWeight = static_cast<std::int64_t>(TravelTimeCost::kDefaultWeight);
static_assert(kCapacityWeight == VehicleCapacityCost::kDefaultWeight &&
                      kTimeWindowWeight == MaxEndTimeCost::kDefaultWeight &&
                      kPairedWeight == PairedRequestCost::kDefaultWeight &&
                      kSameVehicleWeight == SameVehicleCost::kDefaultWeight &&
                      kPrecedenceWeight == PickupBeforeDropoffCost::kDefaultWeight &&
                      kUnassignedWeight == UnassignedRequestsCost::kDefaultWeight &&
                      kTravelWeight == TravelTimeCost::kDefaultWeight,
              "the reference assumes integral default weights");
static_assert(VehicleCapacityCost::kDefaultLevel == optimaru::Level::Hard &&
                      MaxEndTimeCost::kDefaultLevel == optimaru::Level::Hard &&
                      PairedRequestCost::kDefaultLevel == optimaru::Level::Hard &&
                      SameVehicleCost::kDefaultLevel == optimaru::Level::Hard &&
                      PickupBeforeDropoffCost::kDefaultLevel == optimaru::Level::Hard &&
                      UnassignedRequestsCost::kDefaultLevel == optimaru::Level::Medium &&
                      TravelTimeCost::kDefaultLevel == optimaru::Level::Soft,
              "the reference assumes the components' levels");

inline std::int64_t ceilToMinutes(Seconds seconds) {
    return seconds <= 0 ? 0 : (seconds + 59) / 60;
}

// Sets the arrival times of the plan, not its score.
inline Score score(PdpRoutePlan& plan) {
    ScoreCalculator::updateShadowVariables(plan);

    Score score;
    std::int64_t hardPenalty = 0;

    // Each stop's position on its route, for pickup before dropoff.
    std::vector<int> position(plan.nodes.size(), -1);
    for (const Vehicle& vehicle : plan.vehicles) {
        for (std::size_t p = 0; p < vehicle.nodeIndices.size(); ++p)
            position[static_cast<std::size_t>(vehicle.nodeIndices[p])] = static_cast<int>(p);
    }

    // What must fit is the load on board after each stop, not the route's total.
    for (const Vehicle& vehicle : plan.vehicles) {
        std::int64_t load = 0;
        for (int nodeIndex : vehicle.nodeIndices) {
            const Node& node = plan.nodes[static_cast<std::size_t>(nodeIndex)];
            const Delivery& delivery =
                    plan.deliveries[static_cast<std::size_t>(node.deliveryIndex)];
            load += node.pickup ? delivery.demand : -delivery.demand;
            if (load > vehicle.capacity) hardPenalty += kCapacityWeight * (load - vehicle.capacity);
        }
    }

    for (const Node& node : plan.nodes) {
        if (node.vehicleIndex < 0) continue;
        const Seconds serviceFinished = node.arrivalTime + node.serviceDuration;
        if (serviceFinished > node.maxEndTime)
            hardPenalty += kTimeWindowWeight * ceilToMinutes(serviceFinished - node.maxEndTime);
    }

    for (const Delivery& delivery : plan.deliveries) {
        const Node& pickup = plan.nodes[static_cast<std::size_t>(delivery.pickupNodeIndex)];
        const Node& dropoff = plan.nodes[static_cast<std::size_t>(delivery.dropoffNodeIndex)];

        const bool pickupRouted = pickup.vehicleIndex >= 0;
        const bool dropoffRouted = dropoff.vehicleIndex >= 0;
        if (pickupRouted != dropoffRouted) {
            hardPenalty += kPairedWeight;  // half-assigned request
            continue;
        }
        if (!pickupRouted) {
            // Unassigned: medium, below.
            continue;
        }
        if (pickup.vehicleIndex != dropoff.vehicleIndex) {
            hardPenalty += kSameVehicleWeight;  // split across two vehicles
            continue;
        }
        if (position[static_cast<std::size_t>(delivery.pickupNodeIndex)] >
            position[static_cast<std::size_t>(delivery.dropoffNodeIndex)]) {
            hardPenalty += kPrecedenceWeight;  // dropoff before pickup
        }
    }
    score.hard = -hardPenalty;

    for (const Delivery& delivery : plan.deliveries) {
        const Node& pickup = plan.nodes[static_cast<std::size_t>(delivery.pickupNodeIndex)];
        const Node& dropoff = plan.nodes[static_cast<std::size_t>(delivery.dropoffNodeIndex)];
        if (pickup.vehicleIndex < 0 && dropoff.vehicleIndex < 0) {
            score.medium -= kUnassignedWeight * plan.unassignedPenalty(delivery);
        }
    }

    for (const Vehicle& vehicle : plan.vehicles) {
        if (vehicle.nodeIndices.empty()) continue;
        Seconds total = 0;
        int previousLocation = vehicle.startLocationIndex;
        for (int nodeIndex : vehicle.nodeIndices) {
            const int location = plan.nodes[static_cast<std::size_t>(nodeIndex)].locationIndex;
            total += plan.drivingTime(vehicle, previousLocation, location);
            previousLocation = location;
        }
        total += vehicle.endLeg(plan.durationsOf(vehicle), previousLocation);
        score.soft -= kTravelWeight * total;
    }

    return score;
}

}  // namespace pdp::reference

#endif  // PDP_REFERENCE_HPP
