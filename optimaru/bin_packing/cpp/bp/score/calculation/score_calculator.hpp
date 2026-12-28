#ifndef BP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define BP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "bp/model/domain.hpp"

namespace bp {

// The raw total of every default constraint, before the weights. 0 = no violation.
struct RawCosts {
    std::int64_t binCapacity = 0;    // binCapacityCost
    std::int64_t colorConflict = 0;  // colorConflictCost
    std::int64_t itemConflict = 0;   // itemConflictCost
    std::int64_t loadBalance = 0;    // loadBalanceCost
    std::int64_t usedBins = 0;       // usedBinsCost

    bool operator==(const RawCosts& other) const {
        return binCapacity == other.binCapacity && colorConflict == other.colorConflict &&
               itemConflict == other.itemConflict && loadBalance == other.loadBalance &&
               usedBins == other.usedBins;
    }
    bool operator!=(const RawCosts& other) const { return !(*this == other); }
};

// The full recompute: the final score of a default solve, and what the tests check the default
// assembly against. Unassigned items (bin == -1) contribute nothing.
//
//   binCapacityCost    per bin, max(0, load - capacity)
//   colorConflictCost  per bin, coloured items - distinct colours
//   itemConflictCost   listed conflict pairs with both items in one bin
//   loadBalanceCost    per used bin, max(0, even share - load)
//   usedBinsCost       bins with at least one item
class ScoreCalculator {
public:
    static Score score(BinPackingProblem& problem);

    // The raw totals. Prepares the problem first.
    static RawCosts rawCosts(BinPackingProblem& problem);

    // Checks the problem and rebuilds the derived lookups (only while BinPackingProblem::prepared
    // is false; the capacity and the bins are checked on every call). Throws std::invalid_argument
    // on a binCapacity <= 0, a repeated item id, a weight <= 0, a conflict with an unknown item or
    // twice the same one, or a bin outside -1..itemCount() - 1. Every component needs it to have
    // run; the solves and score() call it.
    static void prepare(BinPackingProblem& problem);

    // The check of the bins alone.
    static void requireBinsInRange(const BinPackingProblem& problem);
};

}  // namespace bp

#endif  // BP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
