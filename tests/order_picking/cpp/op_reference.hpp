// An independent scorer for the C++ tests.
#ifndef OP_TEST_REFERENCE_HPP
#define OP_TEST_REFERENCE_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

#include "op/model/domain.hpp"
#include "op/score/calculation/score_calculator.hpp"
#include "op/score/constraint/distance_from_last_pick_task_to_path_origin_cost.hpp"
#include "op/score/constraint/distance_from_previous_pick_task_cost.hpp"
#include "op/score/constraint/order_split_by_trolley_cost.hpp"
#include "op/score/constraint/trolley_capacity_cost.hpp"

namespace op::reference {

// Every default constraint, written out without a component's cost(): only the weights are theirs,
// and the meters between two places, which op_test checks by hand (calculateDistance).

// A component's weight as an integer, on the level it is summed into here.
template <typename Component, optimaru::Level kLevel>
constexpr std::int64_t integralWeight() {
    static_assert(Component::kDefaultLevel == kLevel,
                  "the reference sums this constraint into another level");
    constexpr auto weight = static_cast<std::int64_t>(Component::kDefaultWeight);
    static_assert(weight == Component::kDefaultWeight,
                  "the reference assumes integral default weights");
    return weight;
}

inline constexpr std::int64_t kCapacityWeight =
        integralWeight<TrolleyCapacityCost, optimaru::Level::Hard>();
inline constexpr std::int64_t kPreviousWeight =
        integralWeight<DistanceFromPreviousPickTaskCost, optimaru::Level::Soft>();
inline constexpr std::int64_t kReturnWeight =
        integralWeight<DistanceFromLastPickTaskToPathOriginCost, optimaru::Level::Soft>();
inline constexpr std::int64_t kSplitWeight =
        integralWeight<OrderSplitByTrolleyCost, optimaru::Level::Soft>();

// The score at the default weights, with the derived fields refreshed. An unassigned pick costs
// nothing.
inline Score score(OrderPickingSolution& solution) {
    ScoreCalculator::updateShadowVariables(solution);

    const int trolleyCount = static_cast<int>(solution.trolleys.size());
    const int orderCount = static_cast<int>(solution.orders.size());
    const Warehouse& warehouse = solution.warehouse;
    std::int64_t hard = 0;
    std::int64_t soft = 0;

    // The distances, from the derived fields.
    for (const PickTask& task : solution.pickTasks) {
        if (task.trolleyIndex == -1) continue;  // unassigned: contributes nothing
        const Trolley& trolley = solution.trolleys[task.trolleyIndex];

        // distanceFromPreviousPickTaskCost
        const WarehouseLocation& previousLocation =
                task.previousPickTask != -1 ? solution.pickTasks[task.previousPickTask].location
                                            : trolley.location;
        soft += kPreviousWeight * calculateDistance(warehouse, previousLocation, task.location);

        // distanceFromLastPickTaskToPathOriginCost
        if (task.isLast()) {
            soft += kReturnWeight * calculateDistance(warehouse, task.location, trolley.location);
        }
    }

    // trolleyCapacityCost and orderSplitByTrolleyCost, from volume[trolley][order], the total
    // volume of the order's picks on the trolley.
    std::vector<std::int64_t> volume(static_cast<std::size_t>(trolleyCount) * orderCount, 0);
    std::vector<char> orderOnTrolley(static_cast<std::size_t>(trolleyCount) * orderCount, 0);
    for (int t = 0; t < trolleyCount; ++t) {
        for (int pickIndex : solution.trolleys[t].pickTaskIndices) {
            const PickTask& task = solution.pickTasks[pickIndex];
            const std::size_t cell = static_cast<std::size_t>(t) * orderCount + task.orderIndex;
            volume[cell] += task.volume;
            orderOnTrolley[cell] = 1;
        }
    }
    for (int t = 0; t < trolleyCount; ++t) {
        const Trolley& trolley = solution.trolleys[t];
        std::int64_t requiredBuckets = 0;
        for (int o = 0; o < orderCount; ++o) {
            const std::size_t cell = static_cast<std::size_t>(t) * orderCount + o;
            if (orderOnTrolley[cell]) {
                requiredBuckets +=
                        (volume[cell] + trolley.bucketCapacity - 1) / trolley.bucketCapacity;
            }
        }
        if (requiredBuckets > trolley.bucketCount)
            hard += kCapacityWeight * (requiredBuckets - trolley.bucketCount);
    }
    for (int o = 0; o < orderCount; ++o) {
        std::int64_t distinctTrolleys = 0;
        for (int t = 0; t < trolleyCount; ++t) {
            distinctTrolleys += orderOnTrolley[static_cast<std::size_t>(t) * orderCount + o];
        }
        soft += distinctTrolleys * kSplitWeight;
    }

    return Score{-hard, static_cast<double>(-soft)};
}

}  // namespace op::reference

#endif  // OP_TEST_REFERENCE_HPP
