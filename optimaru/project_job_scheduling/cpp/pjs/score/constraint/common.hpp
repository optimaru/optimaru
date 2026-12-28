#ifndef PJS_SCORE_CONSTRAINT_COMMON_HPP
#define PJS_SCORE_CONSTRAINT_COMMON_HPP

#include <cstdint>
#include <vector>

#include "pjs/model/domain.hpp"
#include "pjs/score/calculation/score_calculator.hpp"
#include "pjs/score/constraint/schedule_dates.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace pjs {

// ---------------------------------------------------------------------------
// Plugin-style constraint components (the school-timetabling pattern)
// ---------------------------------------------------------------------------
// The four project-job-scheduling constraints, one small component each
// on the engine's DecomposedObjective, which every solve searches on.
//
// Unit choice: none of the four constraints decomposes per assigned value, and
// that is the domain's defining property rather than an oversight. Every cost
// here reads the derived dates predecessorsDoneDate -> startDate -> endDate, so
// changing ONE allocation's (execution mode, delay) shifts the dates of its
// whole successor subgraph, and with them the renewable resource profile, the
// project delays and the makespan. A cost that spans the precedence graph
// belongs to no unit, so all four components are GlobalConstraints that read
// one shared context, ScheduleDates (schedule_dates.hpp): it follows the dates
// and the totals that hang on them through the successors that really move.
//
// A constraint of another kind starts from ScheduleAggregateConstraint below:
// one function over the whole schedule and its dates, evaluated once per score.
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
// no violation) in docs/adding-a-cost.md. The full recompute reads the same
// kDefaultWeight constants, so the default assembly scores bit-for-bit like
// ScoreCalculator::score.
//
// Every component requires ScoreCalculator::prepare(schedule) to have run
// (every solve and constraint_costs() call it).

using DecomposedCalculator = optimaru::DecomposedObjective<ProjectJobSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<ProjectJobSchedule>;
using PjsUnitConstraint = optimaru::UnitConstraint<ProjectJobSchedule>;
using PjsGlobalConstraint = optimaru::GlobalConstraint<ProjectJobSchedule>;

// ---------------------------------------------------------------------------
// Constraints on the shared dates
// ---------------------------------------------------------------------------
// The base of a constraint whose cost is a total ScheduleDates keeps: the
// subclass writes cost() from context(), and a move costs it one read.
using ScheduleDatesConstraint =
        optimaru::ContextGlobalConstraint<ProjectJobSchedule, ScheduleDates>;

// ---------------------------------------------------------------------------
// Whole-schedule global constraints
// ---------------------------------------------------------------------------
// The base for a new constraint: the subclass writes `evaluate` against the
// derived dates, and this base evaluates it at most once per change, a pass
// over the schedule per score. A total that can follow single changes belongs
// in ScheduleDates, or in a MemberChangeGlobalConstraint when it reads no date.
struct ScheduleAggregateConstraint : ScheduleDatesConstraint {
    using ScheduleDatesConstraint::ScheduleDatesConstraint;

    // The component's penalty units over the whole schedule. `startDate` /
    // `endDate` are the derived dates, per allocation.
    virtual double evaluate(const ProjectJobSchedule& schedule, const std::vector<int>& startDate,
                            const std::vector<int>& endDate) const = 0;

    double cost() const override {
        ScheduleDates& dates = context();
        if (seen_ != dates.version()) {
            value_ = evaluate(dates.schedule(), dates.startDate(), dates.endDate());
            seen_ = dates.version();
        }
        return value_;
    }

private:
    // The version value_ was taken at. A context's version is at least 1 once
    // it is reset, so 0 = not yet.
    mutable std::uint64_t seen_ = 0;
    mutable double value_ = 0.0;
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_COMMON_HPP
