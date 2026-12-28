#ifndef BP_SCORE_CONSTRAINT_BIN_CAPACITY_COST_HPP
#define BP_SCORE_CONSTRAINT_BIN_CAPACITY_COST_HPP

#include "bp/score/constraint/common.hpp"

namespace bp {

// Load beyond the capacity. Per bin: max(0, summed weight - binCapacity). Without a delta: the
// clamp makes an item's share depend on the whole bin.
struct BinCapacityCost final : BpUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit BinCapacityCost(double weight = kDefaultWeight)
        : BpUnitConstraint("binCapacityCost", weight, kDefaultLevel) {}
    void on_reset(const BinPackingProblem& problem) override { detail::requirePrepared(problem); }
    double cost(const BinPackingProblem& problem, int /*unit*/,
                const std::vector<int>& members) const override {
        std::int64_t load = 0;
        for (int item : members) load += problem.items[item].weight;
        const std::int64_t over = load - problem.binCapacity;
        return over > 0 ? static_cast<double>(over) : 0.0;
    }
};

}  // namespace bp

#endif  // BP_SCORE_CONSTRAINT_BIN_CAPACITY_COST_HPP
