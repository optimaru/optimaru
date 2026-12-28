#ifndef KS_SCORE_CONSTRAINT_COMMON_HPP
#define KS_SCORE_CONSTRAINT_COMMON_HPP

#include <stdexcept>
#include <vector>

#include "ks/model/domain.hpp"
#include "ks/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace ks {

// Base of the seven constraints. The two units are the values: unit 0 holds the unselected items,
// unit 1 the selected ones; an undecided item is in neither. Every constraint depends on the
// selected set as a whole, so all are globals with one total: the exponent shapes it, and a hard
// one is rounded once. Each updates its total when an item joins or leaves unit 1.
//
// Every component needs ScoreCalculator::prepare(problem) to have run.

using DecomposedCalculator = optimaru::DecomposedObjective<KnapsackProblem>;
using ConstraintAssembly = optimaru::ConstraintAssembly<KnapsackProblem>;

namespace detail {

inline void requirePrepared(const KnapsackProblem& problem) {
    if (!problem.prepared) {
        throw std::logic_error(
                "ks constraints require "
                "ScoreCalculator::prepare(problem) first");
    }
}

// Per item: 1 when it is in unit 1.
inline std::vector<char> selectedFlags(const KnapsackProblem& problem,
                                       const std::vector<std::vector<int>>& members_per_unit) {
    std::vector<char> selected(problem.items.size(), 0);
    if (members_per_unit.size() > static_cast<std::size_t>(kSelected)) {
        for (int item : members_per_unit[kSelected]) selected[item] = 1;
    }
    return selected;
}

// Turns joins and leaves of unit 1 into onSelectionChanged().
struct SelectionConstraint : optimaru::MemberChangeGlobalConstraint<KnapsackProblem> {
    using MemberChangeGlobalConstraint::MemberChangeGlobalConstraint;

    void on_member_changed(const KnapsackProblem& problem, int unit,
                           const std::vector<int>& /*members*/, int item, bool joined) final {
        if (unit == kSelected) onSelectionChanged(problem, item, joined);
    }

    // `item` became selected, or stopped being selected.
    virtual void onSelectionChanged(const KnapsackProblem& problem, int item, bool selected) = 0;
};

}  // namespace detail

}  // namespace ks

#endif  // KS_SCORE_CONSTRAINT_COMMON_HPP
