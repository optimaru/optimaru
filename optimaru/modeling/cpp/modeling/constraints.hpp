// The constraint components of a Python model: each one an engine component
// (score/calculation/decomposed_objective.hpp) whose cost is a function of the
// model (cost_function.hpp: a Python function, or its native copy).
//
//   FunctionUnitConstraint    fn(unit, members) -> cost, per unit: the objective
//                             re-costs only the units a move touched
//   FunctionGlobalConstraint  fn(solution) -> cost, on the whole solution: asked
//                             again after every change (the slow tier)
//   ScenarioUnitConstraint    fn(unit, members, scenario) -> cost (or, batched,
//                             fn(unit, members) -> one cost per scenario): per
//                             unit and scenario, summed over the units per
//                             scenario, the totals turned into one number by a
//                             risk measure (risk.hpp). Kept per unit, so a move
//                             re-evaluates only the units it touched, but scored
//                             as a whole: a quantile or CVaR of a sum is not a sum.
//   ScenarioGlobalConstraint  fn(solution, scenario) -> cost (or batched), then
//                             the risk measure
//   UnassignedConstraint      the penalty of what is left unassigned, in C++
//
// They point to the ModelSpec's functions, which hold the Python objects: a
// constraint is made and destroyed on its start's thread, without the GIL.
#ifndef MODELING_CONSTRAINTS_HPP
#define MODELING_CONSTRAINTS_HPP

#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "modeling/cost_function.hpp"
#include "modeling/model.hpp"
#include "modeling/risk.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace modeling {

// What the objective is handed: a hard cost rounded UP to a whole number, so
// that a violation of 0.3 still counts as one (the objective would round it to
// 0 and call the solution feasible). The tolerance keeps a whole number that
// picked up a rounding residue (a mean over scenarios) where it is.
inline double level_cost(double value, optimaru::Level level) {
    return level == optimaru::Level::Hard ? std::ceil(value - 1e-9) : value;
}

// The units a model's constraints are evaluated on: all but the "none" value
// or the pool.
template <typename Solution>
int excluded_unit(const Solution& s) {
    if constexpr (std::is_same_v<Solution, AssignmentSolution>) {
        return s.none;
    } else {
        return s.pool;
    }
}

template <typename Solution>
struct FunctionUnitConstraint final : optimaru::UnitConstraint<Solution> {
    FunctionUnitConstraint(const CostFunction& fn, double weight, std::vector<int> scope)
        : optimaru::UnitConstraint<Solution>(fn.name, weight, fn.level),
          fn_(fn),
          scope_(std::move(scope)) {}

    double cost(const Solution& /*solution*/, int unit,
                const std::vector<int>& members) const override {
        return level_cost(fn_.unit_cost(unit, members), this->level);
    }
    // Every unit but "none" or the pool, which only the unassigned penalty
    // reads (empty scope: there is neither, every unit counts).
    const std::vector<int>* scoped_units() const override {
        return scope_.empty() ? nullptr : &scope_;
    }

private:
    const CostFunction& fn_;
    std::vector<int> scope_;
};

template <typename Solution>
struct UnassignedConstraint final : optimaru::UnitConstraint<Solution> {
    UnassignedConstraint(double weight, optimaru::Level level, int unit,
                         std::vector<double> penalties)
        : optimaru::UnitConstraint<Solution>("unassigned", weight, level),
          scope_{unit},
          penalties_(std::move(penalties)) {}

    double cost(const Solution& /*solution*/, int /*unit*/,
                const std::vector<int>& members) const override {
        double sum = 0.0;
        for (int e : members) sum += penalties_[static_cast<std::size_t>(e)];
        return sum;
    }
    // One penalty per member, whoever else is left out: the objective prices a
    // move by it without making the move.
    bool sums_member_facts() const override { return true; }
    double delta_cost(const Solution& /*solution*/, int /*unit*/,
                      const std::vector<int>& /*members*/, int entity) const override {
        return penalties_[static_cast<std::size_t>(entity)];
    }
    const std::vector<int>* scoped_units() const override { return &scope_; }

private:
    std::vector<int> scope_;
    std::vector<double> penalties_;
};

// The base of the two global functions: what they have seen, and the answer
// kept until the next change.
template <typename Solution>
struct FunctionGlobalBase : optimaru::GlobalConstraint<Solution> {
    FunctionGlobalBase(const CostFunction& fn, double weight)
        : optimaru::GlobalConstraint<Solution>(fn.name, weight, fn.level), fn_(fn) {}

    void reset(const Solution& solution,
               const std::vector<std::vector<int>>& /*members*/) override {
        solution_ = &solution;
        dirty_ = true;
    }
    void on_unit_changed(const Solution& /*solution*/, int /*unit*/,
                         const std::vector<int>& /*members*/) override {
        dirty_ = true;
    }
    double cost() const override {
        if (dirty_) {
            cached_ = level_cost(evaluate(*solution_, nullptr, 0), this->level);
            dirty_ = false;
        }
        return cached_;
    }
    bool supports_preview() const override { return std::is_same_v<Solution, ListSolution>; }
    double preview_cost(const Solution& solution, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        if constexpr (std::is_same_v<Solution, ListSolution>) {
            return level_cost(evaluate(solution, changes, count), this->level);
        } else {
            (void)solution;
            (void)changes;
            (void)count;
            return cost();
        }
    }

protected:
    virtual double evaluate(const Solution& solution, const optimaru::PreviewedUnit* changes,
                            int count) const = 0;

    const CostFunction& fn_;
    mutable FlatSolution flat_;

private:
    const Solution* solution_ = nullptr;
    mutable bool dirty_ = true;
    mutable double cached_ = 0.0;
};

template <typename Solution>
struct FunctionGlobalConstraint final : FunctionGlobalBase<Solution> {
    using FunctionGlobalBase<Solution>::FunctionGlobalBase;

protected:
    double evaluate(const Solution& solution, const optimaru::PreviewedUnit* changes,
                    int count) const override {
        return this->fn_.global_cost(solution, changes, count, this->flat_);
    }
};

template <typename Solution>
struct ScenarioGlobalConstraint final : FunctionGlobalBase<Solution> {
    ScenarioGlobalConstraint(const CostFunction& fn, double weight, Risk risk)
        : FunctionGlobalBase<Solution>(fn, weight), risk_(risk) {}

protected:
    double evaluate(const Solution& solution, const optimaru::PreviewedUnit* changes,
                    int count) const override {
        return risk_value(risk_, this->fn_.global_costs(solution, changes, count, this->flat_));
    }

private:
    Risk risk_;
};

template <typename Solution>
struct ScenarioUnitConstraint final : optimaru::GlobalConstraint<Solution> {
    ScenarioUnitConstraint(const CostFunction& fn, double weight, Risk risk)
        : optimaru::GlobalConstraint<Solution>(fn.name, weight, fn.level), fn_(fn), risk_(risk) {}

    void reset(const Solution& solution, const std::vector<std::vector<int>>& members) override {
        excluded_ = excluded_unit(solution);
        rows_.assign(members.size(), std::vector<double>(fn_.scenarios.size(), 0.0));
        for (std::size_t u = 0; u < members.size(); ++u) {
            if (static_cast<int>(u) != excluded_) {
                rows_[u] = fn_.unit_costs(static_cast<int>(u), members[u]);
            }
        }
    }
    void on_unit_changed(const Solution& /*solution*/, int unit,
                         const std::vector<int>& members) override {
        if (unit != excluded_) {
            rows_[static_cast<std::size_t>(unit)] = fn_.unit_costs(unit, members);
        }
    }
    double cost() const override {
        return level_cost(risk_value(risk_, totals(nullptr, 0)), this->level);
    }

    bool supports_preview() const override { return true; }
    double preview_cost(const Solution& /*solution*/, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        return level_cost(risk_value(risk_, totals(changes, count)), this->level);
    }

private:
    // Summed afresh at every score, unit by unit in order, so the total does
    // not depend on the order of the changes that led to it, and a preview
    // (the touched units' candidate rows in place of theirs) sums exactly as
    // the applied move will.
    std::vector<double> totals(const optimaru::PreviewedUnit* changes, int count) const {
        std::vector<std::vector<double>> candidates(static_cast<std::size_t>(count));
        for (int c = 0; c < count; ++c) {
            if (changes[c].unit != excluded_) {
                candidates[static_cast<std::size_t>(c)] =
                        fn_.unit_costs(changes[c].unit, *changes[c].members);
            }
        }
        std::vector<double> sums(fn_.scenarios.size(), 0.0);
        for (std::size_t u = 0; u < rows_.size(); ++u) {
            const std::vector<double>* r = &rows_[u];
            for (int c = 0; c < count; ++c) {
                if (changes[c].unit == static_cast<int>(u) && changes[c].unit != excluded_) {
                    r = &candidates[static_cast<std::size_t>(c)];
                }
            }
            for (std::size_t s = 0; s < sums.size(); ++s) sums[s] += (*r)[s];
        }
        return sums;
    }

    const CostFunction& fn_;
    Risk risk_;
    int excluded_ = -1;
    std::vector<std::vector<double>> rows_;
};

}  // namespace modeling

#endif  // MODELING_CONSTRAINTS_HPP
