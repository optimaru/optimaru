// The constraint components of a Python model: each one an engine component
// (score/calculation/decomposed_objective.hpp) whose cost is a Python callable.
//
//   PyUnitConstraint      fn(unit, members) -> cost, per unit: the objective
//                         re-costs only the units a move touched
//   PyGlobalConstraint    fn(solution) -> cost, on the whole solution: asked
//                         again after every change (the slow tier)
//   ScenarioUnitConstraint   fn(unit, members, scenario) -> cost (or, batched,
//                         fn(unit, members) -> one cost per scenario): per
//                         unit and scenario, summed over the units per
//                         scenario, the totals turned into one number by a
//                         risk measure (risk.hpp). Kept per unit, so a move
//                         re-evaluates only the units it touched, but scored as
//                         a whole: a quantile or CVaR of a sum is not a sum.
//   ScenarioGlobalConstraint fn(solution, scenario) -> cost (or batched), then
//                         the risk measure
//   UnassignedConstraint  the penalty of what is left unassigned, in C++
//
// Every callable runs on the thread that called solve(), which holds the GIL
// for the whole solve: the bindings do not release it, and a Python model is
// solved single-start (bindings.cpp).
#ifndef MODELING_CONSTRAINTS_HPP
#define MODELING_CONSTRAINTS_HPP

#include <pybind11/pybind11.h>

#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "modeling/model.hpp"
#include "modeling/risk.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace modeling {

namespace py = pybind11;

// A callable's answer as a cost: a finite number, and not negative on the hard
// level (a hard cost is a violation: a negative one would cancel another).
inline double checked_cost(const py::handle& result, const std::string& name,
                           optimaru::Level level) {
    if (!PyNumber_Check(result.ptr())) {
        throw py::type_error("constraint '" + name + "' returned a " +
                             py::type::of(result).attr("__name__").cast<std::string>() +
                             ": a cost is a number");
    }
    const double value = py::float_(py::reinterpret_borrow<py::object>(result));
    if (!std::isfinite(value)) {
        throw std::invalid_argument("constraint '" + name + "' returned " +
                                    py::repr(result).cast<std::string>() +
                                    ": a cost must be finite");
    }
    if (level == optimaru::Level::Hard && value < 0.0) {
        throw std::invalid_argument("constraint '" + name + "' returned " +
                                    py::repr(result).cast<std::string>() +
                                    " on the hard level: a hard cost must be 0 or more");
    }
    return value;
}

// What the objective is handed: a hard cost rounded UP to a whole number, so
// that a violation of 0.3 still counts as one (the objective would round it to
// 0 and call the solution feasible). The tolerance keeps a whole number that
// picked up a rounding residue (a mean over scenarios) where it is.
inline double level_cost(double value, optimaru::Level level) {
    return level == optimaru::Level::Hard ? std::ceil(value - 1e-9) : value;
}

inline py::list to_list(const std::vector<int>& members) {
    py::list out(members.size());
    for (std::size_t i = 0; i < members.size(); ++i) out[i] = py::int_(members[i]);
    return out;
}

// The scenarios' costs of one evaluation: `fn(args..., scenario)` per
// scenario, or the batched `fn(args...)` returning one cost per scenario.
template <typename... Args>
std::vector<double> scenario_costs(const py::object& fn, bool batch, const py::list& scenarios,
                                   const std::string& name, optimaru::Level level, Args&&... args) {
    const std::size_t count = scenarios.size();
    std::vector<double> out;
    out.reserve(count);
    if (batch) {
        const py::object result = fn(args...);
        const py::sequence costs = py::reinterpret_borrow<py::sequence>(result);
        if (!py::isinstance<py::sequence>(result) || costs.size() != count) {
            throw std::invalid_argument("constraint '" + name +
                                        "' is batched: it must return one cost per scenario (" +
                                        std::to_string(count) + ")");
        }
        for (std::size_t s = 0; s < count; ++s) out.push_back(checked_cost(costs[s], name, level));
    } else {
        for (std::size_t s = 0; s < count; ++s) {
            out.push_back(checked_cost(fn(args..., scenarios[s]), name, level));
        }
    }
    return out;
}

// What a global callable sees: the values per entity (None = unassigned or
// not placed) or the lists (the pool left out), with a preview's candidate
// lists in place of the current ones.
inline py::list solution_view(const AssignmentSolution& s) {
    py::list out(s.values.size());
    for (std::size_t e = 0; e < s.values.size(); ++e) {
        const int value = s.values[e];
        out[e] = value < 0 || value == s.none ? py::none() : py::object(py::int_(value));
    }
    return out;
}

inline py::list solution_view(const ListSolution& s,
                              const optimaru::PreviewedUnit* changes = nullptr, int count = 0) {
    const std::size_t lists = s.lists.size() - (s.pool >= 0 ? 1 : 0);
    py::list out(lists);
    for (std::size_t l = 0; l < lists; ++l) {
        const std::vector<int>* members = &s.lists[l];
        for (int c = 0; c < count; ++c) {
            if (changes[c].unit == static_cast<int>(l)) members = changes[c].members;
        }
        out[l] = to_list(*members);
    }
    return out;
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
struct PyUnitConstraint final : optimaru::UnitConstraint<Solution> {
    PyUnitConstraint(std::string name, double weight, optimaru::Level level, py::object fn,
                     std::vector<int> scope)
        : optimaru::UnitConstraint<Solution>(std::move(name), weight, level),
          fn_(std::move(fn)),
          scope_(std::move(scope)) {}

    double cost(const Solution& /*solution*/, int unit,
                const std::vector<int>& members) const override {
        return level_cost(checked_cost(fn_(unit, to_list(members)), this->name, this->level),
                          this->level);
    }
    // Every unit but "none" or the pool, which only the unassigned penalty
    // reads (empty scope: there is neither, every unit counts).
    const std::vector<int>* scoped_units() const override {
        return scope_.empty() ? nullptr : &scope_;
    }

private:
    py::object fn_;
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

// The base of the two global callables: what they have seen, and the answer
// kept until the next change.
template <typename Solution>
struct PyGlobalBase : optimaru::GlobalConstraint<Solution> {
    using optimaru::GlobalConstraint<Solution>::GlobalConstraint;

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
            cached_ = evaluate(solution_view(*solution_));
            dirty_ = false;
        }
        return cached_;
    }
    bool supports_preview() const override { return std::is_same_v<Solution, ListSolution>; }
    double preview_cost(const Solution& solution, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        if constexpr (std::is_same_v<Solution, ListSolution>) {
            return evaluate(solution_view(solution, changes, count));
        } else {
            (void)solution;
            (void)changes;
            (void)count;
            return cost();
        }
    }

protected:
    virtual double evaluate(const py::list& view) const = 0;

private:
    const Solution* solution_ = nullptr;
    mutable bool dirty_ = true;
    mutable double cached_ = 0.0;
};

template <typename Solution>
struct PyGlobalConstraint final : PyGlobalBase<Solution> {
    PyGlobalConstraint(std::string name, double weight, optimaru::Level level, py::object fn)
        : PyGlobalBase<Solution>(std::move(name), weight, level), fn_(std::move(fn)) {}

protected:
    double evaluate(const py::list& view) const override {
        return level_cost(checked_cost(fn_(view), this->name, this->level), this->level);
    }

private:
    py::object fn_;
};

template <typename Solution>
struct ScenarioGlobalConstraint final : PyGlobalBase<Solution> {
    ScenarioGlobalConstraint(std::string name, double weight, optimaru::Level level, py::object fn,
                             bool batch, Risk risk, py::list scenarios)
        : PyGlobalBase<Solution>(std::move(name), weight, level),
          fn_(std::move(fn)),
          batch_(batch),
          risk_(risk),
          scenarios_(std::move(scenarios)) {}

protected:
    double evaluate(const py::list& view) const override {
        return level_cost(risk_value(risk_, scenario_costs(fn_, batch_, scenarios_, this->name,
                                                           this->level, view)),
                          this->level);
    }

private:
    py::object fn_;
    bool batch_;
    Risk risk_;
    py::list scenarios_;
};

template <typename Solution>
struct ScenarioUnitConstraint final : optimaru::GlobalConstraint<Solution> {
    ScenarioUnitConstraint(std::string name, double weight, optimaru::Level level, py::object fn,
                           bool batch, Risk risk, py::list scenarios)
        : optimaru::GlobalConstraint<Solution>(std::move(name), weight, level),
          fn_(std::move(fn)),
          batch_(batch),
          risk_(risk),
          scenarios_(std::move(scenarios)) {}

    void reset(const Solution& solution, const std::vector<std::vector<int>>& members) override {
        excluded_ = excluded_unit(solution);
        rows_.assign(members.size(), std::vector<double>(scenarios_.size(), 0.0));
        for (std::size_t u = 0; u < members.size(); ++u) {
            if (static_cast<int>(u) != excluded_) rows_[u] = row(static_cast<int>(u), members[u]);
        }
    }
    void on_unit_changed(const Solution& /*solution*/, int unit,
                         const std::vector<int>& members) override {
        if (unit != excluded_) rows_[static_cast<std::size_t>(unit)] = row(unit, members);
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
    std::vector<double> row(int unit, const std::vector<int>& members) const {
        return scenario_costs(fn_, batch_, scenarios_, this->name, this->level, unit,
                              to_list(members));
    }
    // Summed afresh at every score, unit by unit in order, so the total does
    // not depend on the order of the changes that led to it, and a preview
    // (the touched units' candidate rows in place of theirs) sums exactly as
    // the applied move will.
    std::vector<double> totals(const optimaru::PreviewedUnit* changes, int count) const {
        std::vector<std::vector<double>> candidates(static_cast<std::size_t>(count));
        for (int c = 0; c < count; ++c) {
            if (changes[c].unit != excluded_) {
                candidates[static_cast<std::size_t>(c)] = row(changes[c].unit, *changes[c].members);
            }
        }
        std::vector<double> sums(scenarios_.size(), 0.0);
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

    py::object fn_;
    bool batch_;
    Risk risk_;
    py::list scenarios_;
    int excluded_ = -1;
    std::vector<std::vector<double>> rows_;
};

}  // namespace modeling

#endif  // MODELING_CONSTRAINTS_HPP
