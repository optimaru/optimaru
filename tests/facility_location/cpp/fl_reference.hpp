#ifndef FL_TEST_REFERENCE_HPP
#define FL_TEST_REFERENCE_HPP

// The default score of a facility location by hand, without the components: the tests compare the
// default assembly with it. A constraint that gets a default weight needs its term here.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "fl/constraints.hpp"
#include "fl/model/domain.hpp"

namespace fl::reference {

// The components' own default weights. They are integral, so the score is computed exactly, in
// int64.
inline constexpr auto kCapacityWeight =
        static_cast<std::int64_t>(FacilityCapacityCost::kDefaultWeight);
inline constexpr auto kSetupWeight = static_cast<std::int64_t>(FacilitySetupCost::kDefaultWeight);
inline constexpr auto kDistanceWeight =
        static_cast<std::int64_t>(DistanceFromFacilityCost::kDefaultWeight);
static_assert(kCapacityWeight == FacilityCapacityCost::kDefaultWeight &&
                      kSetupWeight == FacilitySetupCost::kDefaultWeight &&
                      kDistanceWeight == DistanceFromFacilityCost::kDefaultWeight,
              "the full recompute assumes integral default weights");

// After ScoreCalculator::prepare().
inline Score score(const FacilityLocationProblem& problem) {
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

    // Only facilities with at least one consumer count.
    std::int64_t overCapacity = 0;
    std::int64_t setupCost = 0;
    for (std::size_t f = 0; f < problem.facilities.size(); ++f) {
        if (consumerCnt[f] == 0) continue;
        overCapacity += std::max<std::int64_t>(0, usedDemand[f] - problem.facilities[f].capacity);
        setupCost += problem.facilities[f].setupCost;
    }

    Score score;
    score.hard = -kCapacityWeight * overCapacity;
    // Negated as an integer, so that zero prints as 0 and not -0.
    score.soft = static_cast<double>(-(kSetupWeight * setupCost + kDistanceWeight * distance));
    return score;
}

}  // namespace fl::reference

#endif  // FL_TEST_REFERENCE_HPP
