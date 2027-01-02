// An independent scorer for the C++ tests, of the five constraints with a default weight.
#ifndef BS_TEST_REFERENCE_HPP
#define BS_TEST_REFERENCE_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

#include "bs/model/domain.hpp"
#include "bs/score/calculation/score_calculator.hpp"
#include "bs/score/constraint/box_cost.hpp"
#include "bs/score/constraint/box_type_limit_cost.hpp"
#include "bs/score/constraint/box_weight_cost.hpp"
#include "bs/score/constraint/parcel_fit_cost.hpp"
#include "bs/score/constraint/void_volume_cost.hpp"

namespace bs::reference {

// boxTypeCost, boardAreaCost and shippingCost have weight 0 and are not here. Written out without a
// component's cost(): only the weights are theirs.

// The components' own weights. The hard ones are integral, so the hard level is exact in int64.
inline constexpr auto kFitWeight = static_cast<std::int64_t>(ParcelFitCost::kDefaultWeight);
inline constexpr auto kWeightWeight = static_cast<std::int64_t>(BoxWeightCost::kDefaultWeight);
inline constexpr auto kLimitWeight = static_cast<std::int64_t>(BoxTypeLimitCost::kDefaultWeight);
static_assert(kFitWeight == ParcelFitCost::kDefaultWeight &&
                      kWeightWeight == BoxWeightCost::kDefaultWeight &&
                      kLimitWeight == BoxTypeLimitCost::kDefaultWeight,
              "the reference assumes integral default hard weights");

// The score at the default weights. An unassigned parcel (box == -1) costs nothing.
inline Score score(BoxSizingProblem& problem) {
    ScoreCalculator::prepare(problem);

    const std::size_t boxCount = problem.boxes.size();
    std::vector<std::int64_t> voidOfBox(boxCount, 0);
    std::vector<std::int64_t> quantityOfBox(boxCount, 0);
    std::vector<char> used(boxCount, 0);
    for (std::size_t b = 0; b < boxCount; ++b) used[b] = problem.boxes[b].required ? 1 : 0;

    std::int64_t fitExcess = 0;
    std::int64_t weightExcess = 0;
    for (int p = 0; p < problem.parcelCount(); ++p) {
        const Parcel& parcel = problem.parcels[p];
        const int box = parcel.box;
        if (box < 0) continue;  // unassigned: contributes nothing
        for (std::size_t side = 0; side < 3; ++side) {
            const std::int64_t over = problem.parcelSides[p][side] - problem.boxSides[box][side];
            if (over > 0) fitExcess += over;
        }
        const auto& limit = problem.boxes[box].maxWeight;
        if (limit && parcel.weight > *limit) weightExcess += parcel.weight - *limit;
        const std::int64_t air = problem.boxVolume[box] - problem.parcelVolume[p];
        if (air > 0) voidOfBox[box] += parcel.quantity * air;
        quantityOfBox[box] += parcel.quantity;
        used[box] = 1;
    }

    // boxTypeLimitCost.
    std::int64_t boxTypes = 0;
    for (char u : used) boxTypes += u;
    const std::int64_t overLimit = problem.maxBoxTypes && boxTypes > *problem.maxBoxTypes
                                           ? boxTypes - *problem.maxBoxTypes
                                           : 0;

    // Box by box, cost before void, as the default assembly adds them up: a cost may be fractional,
    // and the same order gives the same double.
    double soft = 0.0;
    for (std::size_t b = 0; b < boxCount; ++b) {
        soft += BoxCost::kDefaultWeight *
                (static_cast<double>(quantityOfBox[b]) * problem.boxes[b].cost);
        soft += VoidVolumeCost::kDefaultWeight * static_cast<double>(voidOfBox[b]);
    }

    Score score;
    score.hard =
            -(kFitWeight * fitExcess + kWeightWeight * weightExcess + kLimitWeight * overLimit);
    score.soft = soft == 0.0 ? 0.0 : -soft;  // a zero penalty is 0, not -0
    return score;
}

}  // namespace bs::reference

#endif  // BS_TEST_REFERENCE_HPP
