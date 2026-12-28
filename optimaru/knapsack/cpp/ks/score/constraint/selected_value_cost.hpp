#ifndef KS_SCORE_CONSTRAINT_SELECTED_VALUE_COST_HPP
#define KS_SCORE_CONSTRAINT_SELECTED_VALUE_COST_HPP

#include <cstdint>
#include <vector>

#include "ks/score/constraint/common.hpp"

namespace ks {

// The value of the selection, the objective. One total: -(selected value), a reward, so it can
// never be hard. With an exponent e it is -(value^e). O(1) per flip.
struct SelectedValueCost final : detail::SelectionConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit SelectedValueCost(double weight = kDefaultWeight)
        : detail::SelectionConstraint("selectedValueCost", weight, kDefaultLevel) {
        reward = true;  // raw cost <= 0; level='hard' refused everywhere
        level_flippable = false;
    }

    void reset(const KnapsackProblem& problem,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(problem);
        value_ = 0;
        const std::vector<char> selected = detail::selectedFlags(problem, members_per_unit);
        for (std::size_t i = 0; i < selected.size(); ++i) {
            if (selected[i]) value_ += problem.items[i].value;
        }
    }

    void onSelectionChanged(const KnapsackProblem& problem, int item, bool selected) override {
        const std::int64_t value = problem.items[item].value;
        value_ += selected ? value : -value;
    }

    double cost() const override { return value_ == 0 ? 0.0 : -static_cast<double>(value_); }

private:
    std::int64_t value_ = 0;
};

}  // namespace ks

#endif  // KS_SCORE_CONSTRAINT_SELECTED_VALUE_COST_HPP
