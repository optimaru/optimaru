#ifndef MC_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define MC_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "mc/model/domain.hpp"

namespace mc {

// The raw cost of every default constraint, before weight and level: per side, or one total.
struct RawCosts {
    std::int64_t fixed[kSideCount] = {0, 0};      // fixedPartitionCost
    std::int64_t same[kSideCount] = {0, 0};       // samePartitionPairsCost
    std::int64_t different[kSideCount] = {0, 0};  // differentPartitionPairsCost
    std::int64_t size[kSideCount] = {0, 0};       // partitionSizeBoundsCost
    std::int64_t imbalance = 0;                   // partitionImbalanceCost
    std::int64_t cut = 0;                         // cutWeightCost = -cut

    std::int64_t fixedTotal() const { return fixed[0] + fixed[1]; }
    std::int64_t sameTotal() const { return same[0] + same[1]; }
    std::int64_t differentTotal() const { return different[0] + different[1]; }
    std::int64_t sizeTotal() const { return size[0] + size[1]; }
};

// The full recompute: the final score of a default solve, and what the tests check the default
// assembly against. It reads none of the derived lookups. For unassigned vertices (-1) see
// mc/model/domain.hpp.
//
//   fixedPartitionCost           per side, fixed vertices that belong on the other one
//   samePartitionPairsCost       per side, split pairs whose first vertex is there
//   differentPartitionPairsCost  per side, pairs with both vertices there
//   partitionSizeBoundsCost      per side, max(0, min - n) + max(0, n - max)
//   partitionImbalanceCost       |n0 - n1|, weight 0
//   cutWeightCost                -(cut weight), a reward
class ScoreCalculator {
public:
    // The score at the default weights, also stored in problem.score; sets problem.scored. Prepares
    // the problem first.
    static Score score(MaxCutProblem& problem);

    // The raw costs. Does not prepare: the indices must be valid.
    static RawCosts rawCosts(const MaxCutProblem& problem);

    static Score scoreOf(const RawCosts& raw);

    // Checks the problem, sizes an empty `side` or `fixedSide` (all -1) and rebuilds the derived
    // lookups on every call, O(vertices + edges + pairs). Throws std::invalid_argument on a
    // repeated vertex id, an index out of range, a negative edge weight, a side outside -1..1, a
    // side vector of the wrong length, or size bounds outside 0 <= min <= max <= |V|.
    static void prepare(MaxCutProblem& problem);
};

}  // namespace mc

#endif  // MC_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
