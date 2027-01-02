#ifndef OP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define OP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "op/model/domain.hpp"

namespace op {

// The derived fields of the picks, the default score, and how many buckets an order takes.
class ScoreCalculator {
public:
    // Sets trolleyIndex, previousPickTask and nextPickTask of every pick task from the pick lists;
    // -1 for all three when it is in no list.
    static void updateShadowVariables(OrderPickingSolution& solution);

    // The score of the default constraints, from nothing. Stored in solution.score too, with the
    // derived fields refreshed. Unassigned pick tasks contribute nothing.
    static Score score(OrderPickingSolution& solution);

    // ceil(orderVolume / bucketVolume).
    static std::int64_t calculateOrderRequiredBuckets(std::int64_t orderVolume,
                                                      std::int64_t bucketVolume) {
        return (orderVolume + (bucketVolume - 1)) / bucketVolume;
    }
};

}  // namespace op

#endif  // OP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
