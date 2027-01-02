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

// The base of the constraints. The engine's units are of no use here: the decoder derives the
// schedule from all (rank, machine option) values together, and changing one rank can move every
// later operation. So every constraint is a global with one total, which the exponent shapes, and
// they share one ScheduleView. It decodes once per score, however many components read it.
//
// A component says what it prices one by one (Per, in score_terms.hpp) and has its raw cost of one
// such item as a static function. The evaluator and the full recompute find the function through
// the catalog, so a new constraint is a new file. Every component needs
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
    std::int64_t total(std::size_t term) { return evaluator_.totals()[term]; }

private:
    ScheduleEvaluator evaluator_;
};

// The place of a component in the catalog, and so of its total in RawTotals. Defined in
// fab/constraints.hpp, once the catalog is known.
template <typename Component>
std::size_t termOf();

// Base of the components: `Component` is the subclass itself, `kPricedPer` what it prices.
template <typename Component, Per kPricedPer>
struct ScheduleViewConstraint
    : optimaru::ContextGlobalConstraint<SemiconductorSchedule, ScheduleView> {
    static constexpr Per kPer = kPricedPer;

    using ContextGlobalConstraint::ContextGlobalConstraint;

    double cost() const override {
        return static_cast<double>(context().total(termOf<Component>()));
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_COMMON_HPP
