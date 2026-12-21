#ifndef PJS_SCORE_CONSTRAINT_COMMON_HPP
#define PJS_SCORE_CONSTRAINT_COMMON_HPP

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "pjs/model/domain.hpp"
#include "pjs/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace pjs {

// ---------------------------------------------------------------------------
// Plugin-style constraint components (the school-timetabling pattern)
// ---------------------------------------------------------------------------
// The four project-job-scheduling constraints, one small component each
// on the engine's DecomposedObjective — an optional assembly path NEXT
// TO the monolithic ProjectJobSchedulingIncrementalScoreCalculator, which
// stays the tuned default fast path.
//
// Unit choice: none of the four rules decomposes per assigned value, and that
// is the domain's defining property rather than an oversight. Every cost here
// reads the derived dates predecessorsDoneDate -> startDate -> endDate, so
// changing ONE allocation's (execution mode, delay) shifts the dates of its
// whole successor subgraph — and with them the renewable resource profile,
// the project delays and the makespan. A cost that spans the precedence graph
// belongs to no unit, so all four components are GlobalConstraints over the
// ScheduleAggregateConstraint base below.
//
// That base trades the monolithic calculator's topological delta propagation
// for something much simpler: any change marks the shared date chain
// (ScheduleDates) stale, the chain is derived once, lazily, on the first read,
// and each component evaluates its aggregate once in cost(). Since cost() runs
// once per score, a move costs one pass over the allocations for the dates and
// one per component instead of O(affected subgraph) — slower than the tuned path, and
// exact by construction rather than by a propagation argument. That is the
// trade this assembly path is for: composability, not peak throughput.
//
// Score levels: the domain scores on hard / medium / soft levels, which it
// folds into the engine's Score as
// `soft = medium * kMediumUnit + soft` (kMediumUnit = 10^9; kMediumFold and
// the MediumFoldOf<ProjectJobSchedule> specialization in domain.hpp). The
// medium component (projectDelayCost) declares Level::Medium at weight 1, in
// medium units; the decomposed calculator keeps a separate medium
// accumulator and applies the fold, so no component carries the 10^9 factor
// in its weight.
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/extending.md. The monolithic calculators read the same
// kDefaultWeight constants, so the default assembly scores bit-for-bit like
// ScoreCalculator::score.
//
// Every component requires ScoreCalculator::prepare(schedule) to have run
// (the solve() overload and the monolithic path both call it).

using DecomposedCalculator = optimaru::DecomposedObjective<ProjectJobSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<ProjectJobSchedule>;
using PjsUnitConstraint = optimaru::UnitConstraint<ProjectJobSchedule>;
using PjsGlobalConstraint = optimaru::GlobalConstraint<ProjectJobSchedule>;

namespace detail {

inline void requirePrepared(const ProjectJobSchedule& schedule) {
    if (!schedule.prepared) {
        throw std::logic_error(
                "pjs constraints require "
                "ScoreCalculator::prepare(schedule) first");
    }
}

// ScoreCalculator::updateDates written into caller-owned vectors instead of
// into the solution's derived fields, so a component can derive the chain from
// the assigned values alone (the engine hands components a const solution,
// and on this path nothing else refreshes the derived fields).
inline void computeDates(const ProjectJobSchedule& schedule, std::vector<int>& startDate,
                         std::vector<int>& endDate) {
    const int count = schedule.allocationCount();
    startDate.assign(count, 0);
    endDate.assign(count, 0);
    for (int a : schedule.topologicalOrder) {
        const Allocation& allocation = schedule.allocations[a];
        int doneDate = 0;
        for (int p : allocation.predecessorAllocations) doneDate = std::max(doneDate, endDate[p]);
        const int value = allocation.modeDelay;
        const int delay = value < 0 ? 0 : schedule.delayOfValue(value);
        const int duration = value < 0 ? 0 : schedule.executionModeOf(a, value).duration;
        startDate[a] = doneDate + delay;
        endDate[a] = startDate[a] + duration;
    }
}

}  // namespace detail

// ---------------------------------------------------------------------------
// The date chain, shared
// ---------------------------------------------------------------------------
// Three of the four constraints read the same derived dates. One context keeps
// them for all of the components in a calculator: it hears every join and
// leave (one notification per change, however many components read it),
// marks itself stale, and derives the chain at most once per score, on the
// first read after a change.
class ScheduleDates final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "pjs.dates";

    // Once per calculator reset, whichever component resets first.
    void resetOnce(const ProjectJobSchedule& schedule) {
        if (!claimReset()) return;
        detail::requirePrepared(schedule);
        schedule_ = &schedule;
        markChanged();
    }

    bool hears_member_changes() const override { return true; }
    void on_member_changed(int /*unit*/, int /*entity*/, bool /*joined*/) override {
        markChanged();
    }

    // Bumped on every change and reset: a component whose cached value was
    // taken at another version evaluates again.
    std::uint64_t version() const { return version_; }
    const ProjectJobSchedule& schedule() const { return *schedule_; }

    const std::vector<int>& startDate() const {
        refresh();
        return startDate_;
    }
    const std::vector<int>& endDate() const {
        refresh();
        return endDate_;
    }
    // How many times the chain was derived since the context was built.
    std::uint64_t derivations() const { return derivations_; }

private:
    void markChanged() {
        ++version_;
        stale_ = true;
    }
    void refresh() const {
        if (!stale_) return;
        detail::computeDates(*schedule_, startDate_, endDate_);
        ++derivations_;
        stale_ = false;
    }

    const ProjectJobSchedule* schedule_ = nullptr;
    std::uint64_t version_ = 0;
    mutable std::vector<int> startDate_;
    mutable std::vector<int> endDate_;
    mutable std::uint64_t derivations_ = 0;
    mutable bool stale_ = true;
};

// ---------------------------------------------------------------------------
// Whole-schedule global constraints
// ---------------------------------------------------------------------------
// Shared base of all four rules: the subclass writes `evaluate` against the
// derived date chain, and this base evaluates it at most once per change.
// The changes reach it through ScheduleDates, so the objective sends the
// component none itself (optimaru::ContextGlobalConstraint).
struct ScheduleAggregateConstraint
    : optimaru::ContextGlobalConstraint<ProjectJobSchedule, ScheduleDates> {
    using ContextGlobalConstraint::ContextGlobalConstraint;

    // The component's penalty units over the whole schedule. `startDate` /
    // `endDate` are the derived chain, empty when needsDates() is false.
    virtual double evaluate(const ProjectJobSchedule& schedule, const std::vector<int>& startDate,
                            const std::vector<int>& endDate) const = 0;

    // Constraints that read only the assigned execution modes (not when they
    // run) opt out of the date chain. The chain is shared, so that saves the
    // pass only when no other picked constraint reads the dates.
    virtual bool needsDates() const { return true; }

    // The shared date chain this component reads.
    const ScheduleDates& dates() const { return context(); }

    double cost() const override {
        const ScheduleDates& dates = context();
        if (seen_ != dates.version()) {
            static const std::vector<int> kNoDates;
            const bool dated = needsDates();
            value_ = evaluate(dates.schedule(), dated ? dates.startDate() : kNoDates,
                              dated ? dates.endDate() : kNoDates);
            seen_ = dates.version();
        }
        return value_;
    }

private:
    mutable std::uint64_t seen_ = 0;
    mutable double value_ = 0.0;
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_COMMON_HPP
