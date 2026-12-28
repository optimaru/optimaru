#ifndef BS_SCORE_CONSTRAINT_COMMON_HPP
#define BS_SCORE_CONSTRAINT_COMMON_HPP

#include <cstdint>
#include <stdexcept>
#include <vector>

#include "bs/model/domain.hpp"
#include "bs/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace bs {

// Bases of the eight constraints. A unit is a candidate box and its members are the parcels that
// ship in it; a box without parcels costs 0. The two constraints on the number of boxes in use are
// globals with one total.
//
// Every component needs ScoreCalculator::prepare(problem) to have run.

using DecomposedCalculator = optimaru::DecomposedObjective<BoxSizingProblem>;
using ConstraintAssembly = optimaru::ConstraintAssembly<BoxSizingProblem>;
using BsUnitConstraint = optimaru::UnitConstraint<BoxSizingProblem>;
using BsGlobalConstraint = optimaru::GlobalConstraint<BoxSizingProblem>;

namespace detail {

inline void requirePrepared(const BoxSizingProblem& problem) {
    if (!problem.prepared) {
        throw std::logic_error(
                "bs constraints require "
                "ScoreCalculator::prepare(problem) first");
    }
}

// A cost that is a sum over a box's parcels; a component writes term().
//
// Without a delta: most steps here are moves on the set of sizes, which move many parcels in one
// batch. cost() alone is asked once per touched box, a delta once per moved parcel, there and back,
// and that measured slower (docs/use-cases/box-sizing/extending.md, step 4).
struct PerParcelConstraint : BsUnitConstraint {
    using BsUnitConstraint::BsUnitConstraint;

    virtual double term(const BoxSizingProblem& problem, int parcel, int box) const = 0;

    void on_reset(const BoxSizingProblem& problem) override { requirePrepared(problem); }
    double cost(const BoxSizingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        double total = 0.0;
        for (int parcel : members) total += term(problem, parcel, unit);
        return total;
    }
};

// Base of the two globals: the number of boxes in use, kept from joins and leaves. A box is in use
// while a parcel ships in it; a required one always is.
struct BoxTypeCount : BsGlobalConstraint {
    using BsGlobalConstraint::BsGlobalConstraint;

    void reset(const BoxSizingProblem& problem,
               const std::vector<std::vector<int>>& members_per_unit) override {
        requirePrepared(problem);
        limit_ = problem.maxBoxTypes ? *problem.maxBoxTypes : -1;
        used_.assign(members_per_unit.size(), 0);
        count_ = 0;
        for (std::size_t box = 0; box < members_per_unit.size(); ++box) {
            if (!members_per_unit[box].empty() || problem.boxes[box].required) {
                used_[box] = 1;
                ++count_;
            }
        }
    }
    void on_unit_changed(const BoxSizingProblem& problem, int unit,
                         const std::vector<int>& members) override {
        const char now = (!members.empty() || problem.boxes[unit].required) ? 1 : 0;
        count_ += now - used_[unit];
        used_[unit] = now;
    }
    bool supports_member_change() const override { return true; }
    void on_member_changed(const BoxSizingProblem& problem, int unit,
                           const std::vector<int>& members, int /*entity*/,
                           bool /*joined*/) override {
        on_unit_changed(problem, unit, members);  // `members` is after the change
    }
    // Only cost() reads the count, and reset() rebuilds it.
    bool idle_at_weight_zero() const override { return true; }

protected:
    int count_ = 0;
    int limit_ = -1;  // maxBoxTypes; -1 = none

private:
    std::vector<char> used_;  // per box: in use
};

}  // namespace detail

}  // namespace bs

#endif  // BS_SCORE_CONSTRAINT_COMMON_HPP
