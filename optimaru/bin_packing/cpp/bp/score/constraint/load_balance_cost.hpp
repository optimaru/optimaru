#ifndef BP_SCORE_CONSTRAINT_LOAD_BALANCE_COST_HPP
#define BP_SCORE_CONSTRAINT_LOAD_BALANCE_COST_HPP

#include "bp/score/constraint/common.hpp"

namespace bp {

// Per bin in use: max(0, share - load). Without a delta: the clamp makes an item's share depend on
// the whole bin.
struct LoadBalanceCost final : BpUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr const char* kDescription =
            "For each bin in use: how far its load is below the even share, the total item weight "
            "divided by the fewest bins that could hold it, rounded down. 0 means every bin in use "
            "carries at least its share.";

    explicit LoadBalanceCost(double weight = kDefaultWeight)
        : BpUnitConstraint("loadBalanceCost", weight, kDefaultLevel) {}
    void on_reset(const BinPackingProblem& problem) override {
        detail::requirePrepared(problem);
        share_ = evenShare(problem);
    }
    double cost(const BinPackingProblem& problem, int /*unit*/,
                const std::vector<int>& members) const override {
        if (members.empty()) return 0.0;
        std::int64_t load = 0;
        for (int item : members) load += problem.items[item].weight;
        return load < share_ ? static_cast<double>(share_ - load) : 0.0;
    }

    // 0 for a problem without items.
    static std::int64_t evenShare(const BinPackingProblem& problem) {
        std::int64_t total = 0;
        for (const Item& item : problem.items) total += item.weight;
        if (total == 0) return 0;
        const std::int64_t fewestBins = (total + problem.binCapacity - 1) / problem.binCapacity;
        return total / fewestBins;
    }

private:
    std::int64_t share_ = 0;
};

}  // namespace bp

#endif  // BP_SCORE_CONSTRAINT_LOAD_BALANCE_COST_HPP
