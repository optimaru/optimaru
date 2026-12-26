#ifndef BP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define BP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "bp/model/domain.hpp"

namespace bp {

// The raw total of each default constraint (0 = no violation), before the
// weights: what score weighs by the components' kDefaultWeight. Each field
// is the sum of that component's per-bin costs (usedBins: its single global
// cost).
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

// The bin-packing score, computed from scratch.
//
// score does a full recompute: the reference the default assembly is checked
// against (in the tests), and the final score of a default solve.
//
// Constraints (Score), the default assembly of bp/constraints.hpp at
// the components' kDefaultWeight (1, but 0 for the opt-in loadBalanceCost):
//   hard 1. binCapacityCost         -(load - capacity) per bin whose load
//                                   exceeds the capacity
//   hard 2. colorConflictCost       -(coloured items - distinct colours) per
//                                   bin: every item beyond the first of its
//                                   colour in a bin
//   hard 3. itemConflictCost        -1 per listed conflict pair whose two
//                                   items share a bin
//   soft 4. usedBinsCost            -1 per bin holding at least one item
//   soft 5. loadBalanceCost         0 by default: only its raw total is computed
// Unassigned items (bin == -1) contribute nothing.
class ScoreCalculator {
public:
    static Score score(BinPackingProblem& problem);

    // The raw totals of the five constraints, the opt-in loadBalance included
    // (runs prepare first).
    static RawCosts rawCosts(BinPackingProblem& problem);

    // Validates the facts and builds the derived lookups (colour classes,
    // resolved conflict pairs and partner lists) the calculators and the
    // components read. The lookups are rebuilt only while
    // BinPackingProblem::prepared is false; the capacity check and the
    // checks on the decision variable run on every call. Throws
    // std::invalid_argument for:
    //   - binCapacity <= 0 ("bin_capacity must be positive"),
    //   - a repeated item id ("item ids must be unique"),
    //   - an item weight <= 0 ("item weights must be positive"),
    //   - a conflict naming an unknown item or the same item twice,
    //   - a bin outside -1..itemCount()-1.
    // Must run before scoring; score, rawCosts, Solver::solve and the
    // bindings' calculate_score / constraint_costs call it, and every
    // component requires it.
    static void prepare(BinPackingProblem& problem);

    // The checks on the decision variable alone (the last bullet above).
    static void requireBinsInRange(const BinPackingProblem& problem);
};

}  // namespace bp

#endif  // BP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
