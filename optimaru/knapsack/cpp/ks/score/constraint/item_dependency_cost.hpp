#ifndef KS_SCORE_CONSTRAINT_ITEM_DEPENDENCY_COST_HPP
#define KS_SCORE_CONSTRAINT_ITEM_DEPENDENCY_COST_HPP

#include <cstdint>
#include <vector>

#include "ks/score/constraint/common.hpp"

namespace ks {

// Selected items whose required item is left out. One total: the (item, required) pairs with the
// item selected and the required one not; a repeated pair counts per copy, a self-dependency never.
// Reads the pairs of the flipped item against its own copy of the selection, O(dependencies of the
// item) per flip.
struct ItemDependencyCost final : detail::SelectionConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ItemDependencyCost(double weight = kDefaultWeight)
        : detail::SelectionConstraint("itemDependencyCost", weight, kDefaultLevel) {}

    void reset(const KnapsackProblem& problem,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(problem);
        selected_ = detail::selectedFlags(problem, members_per_unit);
        unmet_ = 0;
        for (const Dependency& dependency : problem.dependencies) unmet_ += unmetOf(dependency);
    }

    void onSelectionChanged(const KnapsackProblem& problem, int item, bool selected) override {
        for (int d : problem.dependenciesAsItem[item]) unmet_ -= unmetOf(problem.dependencies[d]);
        for (int d : problem.dependenciesAsRequired[item])
            unmet_ -= unmetOf(problem.dependencies[d]);
        selected_[item] = selected ? 1 : 0;
        for (int d : problem.dependenciesAsItem[item]) unmet_ += unmetOf(problem.dependencies[d]);
        for (int d : problem.dependenciesAsRequired[item])
            unmet_ += unmetOf(problem.dependencies[d]);
    }

    double cost() const override { return static_cast<double>(unmet_); }

private:
    std::int64_t unmetOf(const Dependency& dependency) const {
        return selected_[dependency.item] && !selected_[dependency.required] ? 1 : 0;
    }

    std::vector<char> selected_;
    std::int64_t unmet_ = 0;
};

}  // namespace ks

#endif  // KS_SCORE_CONSTRAINT_ITEM_DEPENDENCY_COST_HPP
