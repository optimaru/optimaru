#include "fl/score/score_calculator.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "fl/constraints/distance_from_facility_cost.hpp"
#include "fl/constraints/facility_capacity_cost.hpp"
#include "fl/constraints/facility_setup_cost.hpp"

namespace fl {

namespace {

// The monolithic score is the default assembly, so it reads the same
// constants the components carry. Integral, so the soft level is computed
// exactly, in int64.
constexpr auto kCapacityWeight = static_cast<std::int64_t>(FacilityCapacityCost::kDefaultWeight);
constexpr auto kSetupWeight = static_cast<std::int64_t>(FacilitySetupCost::kDefaultWeight);
constexpr auto kDistanceWeight =
        static_cast<std::int64_t>(DistanceFromFacilityCost::kDefaultWeight);
static_assert(kCapacityWeight == FacilityCapacityCost::kDefaultWeight &&
                      kSetupWeight == FacilitySetupCost::kDefaultWeight &&
                      kDistanceWeight == DistanceFromFacilityCost::kDefaultWeight,
              "the monolithic calculator assumes integral default weights");

}  // namespace

void ScoreCalculator::prepare(FacilityLocationProblem& problem) {
    if (problem.prepared) return;

    const int facilityCount = problem.facilityCount();
    const int consumerCount = problem.consumerCount();
    if (!problem.distances.empty()) {
        if (static_cast<int>(problem.distances.size()) != consumerCount) {
            throw std::invalid_argument(
                    "distances has " + std::to_string(problem.distances.size()) +
                    " rows; it needs one per consumer (" + std::to_string(consumerCount) + ")");
        }
        for (int c = 0; c < consumerCount; ++c) {
            const auto& row = problem.distances[c];
            if (static_cast<int>(row.size()) != facilityCount) {
                throw std::invalid_argument("distances row " + std::to_string(c) + " has " +
                                            std::to_string(row.size()) +
                                            " values; it needs one per facility (" +
                                            std::to_string(facilityCount) + ")");
            }
            for (std::int64_t meters : row) {
                if (meters < 0) {
                    throw std::invalid_argument("distances row " + std::to_string(c) +
                                                " has a negative distance");
                }
            }
        }
    }
    for (const Consumer& consumer : problem.consumers) {
        if (!(consumer.distanceWeight >= 0.0) || !std::isfinite(consumer.distanceWeight)) {
            throw std::invalid_argument("consumer " + consumer.id +
                                        ": distance_weight must be finite and non-negative");
        }
    }
    const std::size_t cells = static_cast<std::size_t>(consumerCount) * facilityCount;
    problem.distanceMeters.assign(cells, 0);
    problem.weightedDistance.assign(cells, 0);
    for (int c = 0; c < consumerCount; ++c) {
        const double weight = problem.consumers[c].distanceWeight;
        for (int f = 0; f < facilityCount; ++f) {
            const std::size_t cell = static_cast<std::size_t>(c) * facilityCount + f;
            const std::int64_t meters = problem.metersBetween(c, f);
            problem.distanceMeters[cell] = meters;
            // Weight 1 keeps the meters exactly (no round trip through double).
            problem.weightedDistance[cell] =
                    weight == 1.0 ? meters
                                  : static_cast<std::int64_t>(
                                            std::llround(static_cast<double>(meters) * weight));
        }
    }

    problem.prepared = true;
}

Score ScoreCalculator::score(FacilityLocationProblem& problem) {
    prepare(problem);

    // Per-facility aggregates of the assigned consumers.
    std::vector<std::int64_t> usedDemand(problem.facilities.size(), 0);
    std::vector<int> consumerCnt(problem.facilities.size(), 0);

    std::int64_t distance = 0;  // soft 3 (meters x distance weight, unweighted by the constraint)
    for (int c = 0; c < problem.consumerCount(); ++c) {
        const Consumer& consumer = problem.consumers[c];
        if (!consumer.isAssigned()) continue;  // unassigned: contributes nothing
        usedDemand[consumer.facility] += consumer.demand;
        ++consumerCnt[consumer.facility];
        distance += problem.weightedDistanceOf(c, consumer.facility);
    }

    // hard 1: facilityCapacityCost — only facilities with at least one
    // assigned consumer are penalized.
    std::int64_t overCapacity = 0;
    // soft 2: facilitySetupCost — each used facility once (unweighted).
    std::int64_t setupCost = 0;
    for (std::size_t f = 0; f < problem.facilities.size(); ++f) {
        if (consumerCnt[f] == 0) continue;
        overCapacity += std::max<std::int64_t>(0, usedDemand[f] - problem.facilities[f].capacity);
        setupCost += problem.facilities[f].setupCost;
    }

    Score score;
    score.hard = -kCapacityWeight * overCapacity;
    // Negate in integer space so a zero penalty prints as 0, not -0.
    score.soft = static_cast<double>(-(kSetupWeight * setupCost + kDistanceWeight * distance));
    problem.score = score;
    return score;
}

}  // namespace fl
