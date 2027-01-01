#ifndef FAB_SCORE_CONSTRAINT_COMMON_HPP
#define FAB_SCORE_CONSTRAINT_COMMON_HPP

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <vector>

#include "fab/model/domain.hpp"
#include "fab/score/calculation/evaluator.hpp"
#include "fab/score/calculation/score_terms.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace fab {

// Bases of the 20 constraints. There is no unit: the decoder derives the schedule from all (rank,
// machine option) values together, and changing one rank can move every later operation. So all of
// them are globals with one total, which the exponent shapes, and they share one ScheduleView. It
// decodes once per score, however many components read it, and each component reports its own term.
//
// A component's cost of one unit (a row, lot, machine, resource, pin or machine group) is a static
// function of its struct, called by the view and by the full recompute. Every component needs
// ScoreCalculator::prepare(schedule) to have run.

using DecomposedCalculator = optimaru::DecomposedObjective<SemiconductorSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<SemiconductorSchedule>;
using FabGlobalConstraint = optimaru::GlobalConstraint<SemiconductorSchedule>;

namespace detail {

inline void requirePrepared(const SemiconductorSchedule& schedule) {
    if (!schedule.prepared) {
        throw std::logic_error(
                "fab constraints require "
                "ScoreCalculator::prepare(schedule) first");
    }
}

}  // namespace detail

// The shared view of a calculator: one ScheduleEvaluator, reset once per calculator reset, that
// hears every changed value once.
struct ScheduleView final : optimaru::ResetOnceContext {
    static constexpr const char* kKey = "fab.schedule";

    bool hears_member_changes() const override { return true; }
    void on_member_changed(int /*unit*/, int row, bool /*joined*/) override {
        evaluator_.markChanged(row);
    }
    void reset_once(const SemiconductorSchedule& schedule) {
        detail::requirePrepared(schedule);
        if (!claim_reset()) return;
        evaluator_.reset(schedule);
    }
    std::int64_t total(Term term) { return evaluator_.totals()[termIndex(term)]; }

private:
    ScheduleEvaluator evaluator_;
};

// Base of the 20 components: the subclass names its Term.
struct ScheduleViewConstraint
    : optimaru::ContextGlobalConstraint<SemiconductorSchedule, ScheduleView> {
    ScheduleViewConstraint(std::string constraint_name, double constraintWeight,
                           optimaru::Level constraintLevel, Term term)
        : ContextGlobalConstraint(std::move(constraint_name), constraintWeight, constraintLevel),
          term_(term) {}

    Term term() const { return term_; }
    double cost() const override { return static_cast<double>(context().total(term_)); }

private:
    Term term_;
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_COMMON_HPP
