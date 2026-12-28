#ifndef BP_SCORE_CONSTRAINT_ITEM_CONFLICT_COST_HPP
#define BP_SCORE_CONSTRAINT_ITEM_CONFLICT_COST_HPP

#include "bp/score/constraint/common.hpp"

namespace bp {

// Conflict pairs in one bin. Per bin: the listed pairs with both items in it (a pair listed twice
// or reversed counts per listing). The exponent shapes the bin's count. An item adds the number of
// its partners among the other members: O(partners + members), O(1) without conflicts.
struct ItemConflictCost final : BpUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ItemConflictCost(double weight = kDefaultWeight)
        : BpUnitConstraint("itemConflictCost", weight, kDefaultLevel) {}
    void on_reset(const BinPackingProblem& problem) override {
        detail::requirePrepared(problem);
        mark_.assign(problem.items.size(), 0);
    }
    double cost(const BinPackingProblem& problem, int /*unit*/,
                const std::vector<int>& members) const override {
        // Every pair inside the bin is seen from both of its items.
        for (int item : members) mark_[item] = 1;
        int twice = 0;
        for (int item : members) {
            for (int partner : problem.conflictPartners[item]) twice += mark_[partner];
        }
        for (int item : members) mark_[item] = 0;
        return static_cast<double>(twice / 2);
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const BinPackingProblem& problem, int /*unit*/,
                      const std::vector<int>& members, int entity) const override {
        const std::vector<int>& partners = problem.conflictPartners[entity];
        if (partners.empty()) return 0.0;
        for (int partner : partners)
            ++mark_[partner];  // multiplicity: a pair listed twice counts 2
        int together = 0;
        for (int item : members) {
            if (item != entity) together += mark_[item];
        }
        for (int partner : partners) mark_[partner] = 0;
        return static_cast<double>(together);
    }

private:
    // Scratch: one counter per item, all 0 between calls.
    mutable std::vector<int> mark_;
};

}  // namespace bp

#endif  // BP_SCORE_CONSTRAINT_ITEM_CONFLICT_COST_HPP
