#ifndef ALB_SCORE_CONSTRAINT_COMMON_HPP
#define ALB_SCORE_CONSTRAINT_COMMON_HPP

#include <stdexcept>
#include <vector>

#include "alb/model/domain.hpp"
#include "alb/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace alb {

// Bases of the ten constraints. A unit is a station and its members are the tasks on it; an
// unassigned task is in no unit and costs nothing. Costs per station are unit constraints; costs
// across stations are globals with one total, updated per task that joins or leaves a station.
//
// Every component needs ScoreCalculator::prepare(problem) to have run. It may read other tasks'
// `station` from the solution: the calculator's member lists follow every single change.

using DecomposedCalculator = optimaru::DecomposedObjective<AssemblyLineBalancingProblem>;
using ConstraintAssembly = optimaru::ConstraintAssembly<AssemblyLineBalancingProblem>;
using AlbUnitConstraint = optimaru::UnitConstraint<AssemblyLineBalancingProblem>;

namespace detail {

inline void requirePrepared(const AssemblyLineBalancingProblem& problem) {
    if (!problem.prepared) {
        throw std::logic_error(
                "alb constraints require "
                "ScoreCalculator::prepare(problem) first");
    }
}

}  // namespace detail

// A cost that is a sum over the tasks of a station. The subclass writes `taskCost`; the cost and
// the exact O(1) delta follow. The exponent shapes the sum per station.
struct PerTaskConstraint : AlbUnitConstraint {
    using AlbUnitConstraint::AlbUnitConstraint;

    // What `task` costs while it is on `station`.
    virtual double taskCost(const AssemblyLineBalancingProblem& problem, int station,
                            int task) const = 0;

    void on_reset(const AssemblyLineBalancingProblem& problem) override {
        detail::requirePrepared(problem);
    }
    double cost(const AssemblyLineBalancingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        double total = 0.0;
        for (int task : members) total += taskCost(problem, unit, task);
        return total;
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const AssemblyLineBalancingProblem& problem, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return taskCost(problem, unit, entity);
    }
};

// Base of the four globals: their totals follow from joins and leaves alone.
using MemberChangeGlobalConstraint =
        optimaru::MemberChangeGlobalConstraint<AssemblyLineBalancingProblem>;

}  // namespace alb

#endif  // ALB_SCORE_CONSTRAINT_COMMON_HPP
