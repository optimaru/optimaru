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

// Bases of the four constraints. Each cost reads dates or modes across the whole schedule: one
// changed allocation shifts the dates of all its successors, and with them the resource use, the
// delays and the makespan. So there is no unit, all four are globals with one total, and they share
// one context, ScheduleDates, which follows the dates only where they move.
//
// Every component needs ScoreCalculator::prepare(schedule) to have run. A constraint of your own
// can start from ScheduleAggregateConstraint below: one function over the whole schedule and its
// dates.

using DecomposedCalculator = optimaru::DecomposedObjective<ProjectJobSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<ProjectJobSchedule>;
using PjsUnitConstraint = optimaru::UnitConstraint<ProjectJobSchedule>;
using PjsGlobalConstraint = optimaru::GlobalConstraint<ProjectJobSchedule>;

// Base of a constraint whose cost is a total ScheduleDates keeps: the subclass reads it from
// context() in cost().
using ScheduleDatesConstraint =
        optimaru::ContextGlobalConstraint<ProjectJobSchedule, ScheduleDates>;

// Base for a new constraint: the subclass writes `evaluate`, which runs at most once per change and
// passes over the whole schedule. A total that can follow single changes is cheaper in
// ScheduleDates, or in a MemberChangeGlobalConstraint when it reads no date.
struct ScheduleAggregateConstraint : ScheduleDatesConstraint {
    using ScheduleDatesConstraint::ScheduleDatesConstraint;

    // The raw cost of the whole schedule. `startDate` / `endDate` are the derived dates per
    // allocation.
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
    // The version value_ was taken at; 0 = not yet (a context's version is at least 1 after a
    // reset).
    mutable std::uint64_t seen_ = 0;
    mutable double value_ = 0.0;
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_COMMON_HPP
