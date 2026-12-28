#ifndef BS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define BS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "bs/model/domain.hpp"

namespace bs {

// The full recompute: the final score of a default solve, and what the tests check the default
// assembly against. Unassigned parcels (box == -1) contribute nothing.
//
//   parcelFitCost      length by which a parcel exceeds its box, over the sorted sides
//   boxWeightCost      parcel weight above its box's maxWeight
//   boxTypeLimitCost   distinct boxes in use above maxBoxTypes
//   voidVolumeCost     quantity * (box volume - parcel volume)
//   boxCost            quantity * the box's cost
//
// boxTypeCost, boardAreaCost and shippingCost have weight 0 and are not computed here.
class ScoreCalculator {
public:
    static Score score(BoxSizingProblem& problem);

    // Checks the values and fills the lookup tables (sorted sides, volumes). Needed before scoring;
    // score() and solve() call it. On a prepared problem it only checks maxBoxTypes and the
    // parcels' boxes, which stay writable.
    //
    // Throws std::invalid_argument naming the box or the parcel for: no candidate box, a repeated
    // or empty id, a side outside 1..kMaxSide, a weight or maxWeight outside 0..kMaxWeight, a
    // quantity below 1, a cost that is negative or not finite, maxBoxTypes below 1, a box index
    // outside -1..boxCount-1, or a shipped volume that could pass kMaxVolume. For the shipping
    // prices: a dimDivisor below 1; a rate table that repeats a zone, has no breaks, breaks out of
    // order or a price that is negative or not finite; a parcel without a rate table (when it has a
    // zone or there are tables); a billed weight above its table's top break in a box that takes
    // the parcel, or one that could pass kMaxVolume in total.
    static void prepare(BoxSizingProblem& problem);

    // Throws when no assignment could be feasible: a parcel that fits none of the candidates (by
    // size and weight), or more required boxes than maxBoxTypes. The message describes the first
    // such parcel and names up to five more. Needs prepare().
    static void requireSolvable(const BoxSizingProblem& problem);

    // The largest side and weight, and the bound on the shipped volume (summed quantities times the
    // largest box volume): below it every volume sum is an exact double.
    static constexpr std::int64_t kMaxSide = 2000000;
    static constexpr std::int64_t kMaxWeight = 1000000000000;     // 1e12
    static constexpr std::int64_t kMaxVolume = 9007199254740992;  // 2^53
};

}  // namespace bs

#endif  // BS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
