#ifndef BP_SCORE_CONSTRAINT_LOAD_BALANCE_COST_HPP
#define BP_SCORE_CONSTRAINT_LOAD_BALANCE_COST_HPP

#include "bp/score/constraint/common.hpp"

namespace bp {

// Soft, off by default (weight 0): loadBalanceCost — the load a bin in use is
// short of the even share. The even share is the total item weight divided by
// the fewest bins that could hold it, ceil(total / binCapacity), rounded
// down. Raw cost per bin = max(0, share - load) for a bin holding at least one
// item, so 0 = every bin in use carries its share (an empty bin costs 0).
//
// No delta contract: the clamp makes the cost a function of the whole bin,
// not a sum of per-item terms (see binCapacityCost).
struct LoadBalanceCost final : BpUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LoadBalanceCost(double weight = kDefaultWeight)
        : BpUnitConstraint("loadBalanceCost", weight, kDefaultLevel) {}
    // One number per solve: cost() below is then one pass over the bin's items.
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
    std::int64_t share_ = 0;  // the even share of this solve's problem
};

}  // namespace bp

#endif  // BP_SCORE_CONSTRAINT_LOAD_BALANCE_COST_HPP
