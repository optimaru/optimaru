#include "fl/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "fl/score/constraint/distance_from_facility_cost.hpp"
#include "fl/score/constraint/facility_capacity_cost.hpp"
#include "fl/score/constraint/facility_setup_cost.hpp"
#include "optimaru/utils/unique_ids.hpp"

namespace fl {

namespace {

// The full recompute is the default assembly, so it reads the same
// constants the components carry. Integral, so the soft level is computed
// exactly, in int64.
constexpr auto kCapacityWeight = static_cast<std::int64_t>(FacilityCapacityCost::kDefaultWeight);
constexpr auto kSetupWeight = static_cast<std::int64_t>(FacilitySetupCost::kDefaultWeight);
constexpr auto kDistanceWeight =
        static_cast<std::int64_t>(DistanceFromFacilityCost::kDefaultWeight);
static_assert(kCapacityWeight == FacilityCapacityCost::kDefaultWeight &&
                      kSetupWeight == FacilitySetupCost::kDefaultWeight &&
                      kDistanceWeight == DistanceFromFacilityCost::kDefaultWeight,
              "the full recompute assumes integral default weights");

}  // namespace

void ScoreCalculator::prepare(FacilityLocationProblem& problem) {
    // The assignment is writable after a prepare (Python: set_assignment, consumers), and
    // `prepared` does not cover it, so it is checked on every call. O(consumers).
    problem.checkAssignment();
    if (problem.prepared) return;

    // Results are read by id, so every id names one thing.
    optimaru::require_unique_ids(problem.facilities, "facility");
    optimaru::require_unique_ids(problem.consumers, "consumer");

    const int facilityCount = problem.facilityCount();
    const int consumerCount = problem.consumerCount();
    problem.checkDistances();
    for (const Consumer& consumer : problem.consumers) {
        if (!(consumer.distanceWeight >= 0.0) || !std::isfinite(consumer.distanceWeight)) {
            throw std::invalid_argument("consumer " + consumer.id +
                                        ": distance_weight must be finite and non-negative");
        }
    }
    const std::size_t cells = static_cast<std::size_t>(consumerCount) * facilityCount;
    problem.distanceMeters.assign(cells, 0);
    problem.weightedDistance.assign(cells, 0);
    // Exactness bound: no assignment can sum to more than every consumer at its farthest
    // facility, so that sum stays at or below 2^53 (doubles hold every integer up to it).
    const auto limit = static_cast<double>(FacilityLocationProblem::kMaxExactCost);
    std::int64_t farthestSum = 0;  // each term <= 2^53, so int64 holds 1023 of them
    for (int c = 0; c < consumerCount; ++c) {
        const double weight = problem.consumers[c].distanceWeight;
        std::int64_t farthest = 0;
        for (int f = 0; f < facilityCount; ++f) {
            const std::size_t cell = static_cast<std::size_t>(c) * facilityCount + f;
            const std::int64_t meters = problem.metersBetween(c, f);
            problem.distanceMeters[cell] = meters;
            // Weight 1 keeps the meters exactly (no round trip through double).
            std::int64_t weighted = meters;
            if (weight != 1.0) {
                const double product = static_cast<double>(meters) * weight;
                if (!(product <= limit)) {
                    throw std::invalid_argument(
                            "consumer " + problem.consumers[c].id +
                            ": distance x distance_weight is above 2^53; use a smaller weight "
                            "or coarser units");
                }
                weighted = static_cast<std::int64_t>(std::llround(product));
            }
            problem.weightedDistance[cell] = weighted;
            farthest = std::max(farthest, weighted);
        }
        farthestSum += farthest;
        if (farthestSum > FacilityLocationProblem::kMaxExactCost) break;
    }
    if (farthestSum > FacilityLocationProblem::kMaxExactCost) {
        throw std::invalid_argument(
                "the weighted distances can sum above 2^53, where the score stops being exact; "
                "use smaller distance weights or coarser units");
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
