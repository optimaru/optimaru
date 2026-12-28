#ifndef KS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define KS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "ks/model/domain.hpp"

namespace ks {

// The full recompute: the final score of a default solve, and what the tests check the default
// assembly against. It reads none of the derived lookups. Undecided items (selected == -1) count as
// not selected.
//
//   knapsackCapacityCost      max(0, selected weight - capacity)
//   resourceCapacityCost      per declared resource, max(0, selected usage - capacity)
//   mandatoryItemsCost        mandatory entries not selected
//   forbiddenItemsCost        forbidden entries selected
//   selectionGroupBoundsCost  per group, max(0, min - n) + max(0, n - max)
//   itemDependencyCost        (item, required) pairs with only the item selected
//   selectedValueCost         -(selected value), a reward

// The raw total of every default constraint, before weight and level, all >= 0. `value` is the
// selected value; selectedValueCost is its negative.
struct RawCosts {
    std::int64_t capacityOverflow = 0;   // knapsackCapacityCost
    std::int64_t resourceOverflow = 0;   // resourceCapacityCost
    std::int64_t missingMandatory = 0;   // mandatoryItemsCost
    std::int64_t chosenForbidden = 0;    // forbiddenItemsCost
    std::int64_t groupViolation = 0;     // selectionGroupBoundsCost
    std::int64_t unmetDependencies = 0;  // itemDependencyCost
    std::int64_t value = 0;              // selectedValueCost (as +value)

    bool operator==(const RawCosts& other) const {
        return capacityOverflow == other.capacityOverflow &&
               resourceOverflow == other.resourceOverflow &&
               missingMandatory == other.missingMandatory &&
               chosenForbidden == other.chosenForbidden && groupViolation == other.groupViolation &&
               unmetDependencies == other.unmetDependencies && value == other.value;
    }
    bool operator!=(const RawCosts& other) const { return !(*this == other); }
};

class ScoreCalculator {
public:
    // The score at the default weights, also stored in problem.score. Prepares the problem first.
    static Score score(KnapsackProblem& problem);

    // The raw totals. Prepares the problem first; leaves problem.score alone.
    static RawCosts rawCosts(KnapsackProblem& problem);

    // Checks the problem and rebuilds the derived lookups on every call, O(items + references).
    // Throws std::invalid_argument on an index out of range, a weight <= 0, a negative value,
    // capacity or usage, a repeated item or resource id, a group that lists an item twice or has
    // bounds outside 0 <= min <= max <= size, an item both mandatory and forbidden, or a selection
    // outside -1..1.
    static void prepare(KnapsackProblem& problem);
};

}  // namespace ks

#endif  // KS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
