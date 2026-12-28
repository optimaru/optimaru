#ifndef OP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define OP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "op/model/domain.hpp"

namespace op {

// The total of every default constraint at its default weight (kDefaultWeight * raw cost,
// positive), summed over the trolleys. For the tests and the demo output.
struct ConstraintTotals {
    // The buckets the trolleys are short of. A trolley needs ceil(volume / bucketCapacity) buckets
    // per order on it, since orders do not share buckets.
    std::int64_t trolleyCapacityCost = 0;

    // From the previous pick, or the trolley's start, to each pick.
    std::int64_t distanceFromPreviousPickTaskCost = 0;

    // From each trolley's last pick back to its start.
    std::int64_t distanceFromLastPickTaskToPathOriginCost = 0;

    // 1000 * the (order, trolley) pairs.
    std::int64_t orderSplitByTrolleyCost = 0;

    Score toScore() const {
        return {-trolleyCapacityCost,
                static_cast<double>(-(distanceFromPreviousPickTaskCost +
                                      distanceFromLastPickTaskToPathOriginCost +
                                      orderSplitByTrolleyCost))};
    }
};

// The full recompute: the final score of a default solve, and what the tests check the default
// assembly against. Unassigned pick tasks contribute nothing.
class ScoreCalculator {
public:
    // Sets trolleyIndex, previousPickTask and nextPickTask of every pick task from the pick lists;
    // -1 for all three when it is in no list.
    static void updateShadowVariables(OrderPickingSolution& solution);

    // Refreshes the derived fields, then computes the totals from them.
    static ConstraintTotals calculateTotals(OrderPickingSolution& solution);

    // calculateTotals as a Score, also stored in solution.score.
    static Score score(OrderPickingSolution& solution);

    // ceil(orderVolume / bucketVolume).
    static std::int64_t calculateOrderRequiredBuckets(std::int64_t orderVolume,
                                                      std::int64_t bucketVolume) {
        return (orderVolume + (bucketVolume - 1)) / bucketVolume;
    }
};

}  // namespace op

#endif  // OP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
