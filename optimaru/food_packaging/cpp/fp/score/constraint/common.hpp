#ifndef FP_SCORE_CONSTRAINT_COMMON_HPP
#define FP_SCORE_CONSTRAINT_COMMON_HPP

#include <memory>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

#include "fp/model/domain.hpp"
#include "fp/score/calculation/score_calculator.hpp"
#include "fp/score/constraint/line_times.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace fp {

// ---------------------------------------------------------------------------
// Constraint components
// ---------------------------------------------------------------------------
// The five constraints of this use case, one small component each on the
// engine's DecomposedObjective. Every solve scores on an assembly of them:
// the default one (addDefaultConstraints) or the caller's picks.
//
// Unit choice: with the sequence shape the calculator's unit is one list,
// i.e. one packaging line; members are its movable jobs IN PRODUCTION ORDER,
// as engine element ids (the engine does not see a pinned job). Three rules
// are per-line sums over that ordered chain and run as UnitConstraints over
// the lines (PerLineConstraint: the unassigned pool list is no line, so it is
// not one of their units).
// The other two belong to no single line: operatorCleaningConflictCost pairs
// jobs whose LINES share an operator (two different lines, generally), and
// unassignedJobsCost counts the jobs in no list at all: both are
// GlobalConstraints.
//
// A component never reads the Job derived fields (lineIndex,
// startCleaning/startProduction/endDateTime): the built-in ones read
// detail::LineTimes, which walks a line once for all five, and a component of
// one's own can walk one with detail::walkChain. The sequence path re-costs a
// touched list whole, so no delta contract is needed. A move preview asks
// cost() for a list the schedule does not hold yet, so a unit constraint
// reads the `members` it is given and not the schedule's own list.
//
// Score levels: the score has three levels (hard / medium / soft), which this
// domain folds into the engine's Score as
// `soft = medium * kMediumUnit + soft` (kMediumUnit = 10^10; kMediumFold and
// the MediumFoldOf<PackagingSchedule> specialization in domain.hpp). The two
// medium components (afterIdealEndTimeCost, unassignedJobsCost) declare
// Level::Medium at weight 1, in medium units; the decomposed calculator keeps
// a separate medium accumulator and applies the fold, so no component carries
// the 10^10 factor in its weight.
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/adding-a-cost.md. The full recompute, ScoreCalculator, reads the same
// kDefaultWeight constants, so the default assembly scores bit-for-bit like
// ScoreCalculator::score.
//
// Every component requires ScoreCalculator::prepare(schedule) to have run
// (both solve() overloads call it).

using DecomposedCalculator = optimaru::DecomposedObjective<PackagingSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<PackagingSchedule>;
using FpUnitConstraint = optimaru::UnitConstraint<PackagingSchedule>;
using FpGlobalConstraint = optimaru::GlobalConstraint<PackagingSchedule>;

namespace detail {

// The base of the per-line components: a unit constraint that EVALUATES the
// packaging lines and not the unassigned pool list (scoped_units() = 0 ..
// lines - 1, set at reset). The pool's cost is 0 either way, so no score
// changes; what the scope decides is where the literal offset formula
// (clip = false) charges shape_cost(0 - offset): every line, an empty one
// included, and never the pool, which is no line. constraint_costs() reports
// the scope as "units", so the Python score() charges the same lines.
struct PerLineConstraint : optimaru::UnitConstraint<PackagingSchedule> {
    using optimaru::UnitConstraint<PackagingSchedule>::UnitConstraint;

    void on_reset(const PackagingSchedule& schedule) override {
        requirePrepared(schedule);
        lines_.resize(static_cast<std::size_t>(schedule.lineCount()));
        std::iota(lines_.begin(), lines_.end(), 0);
    }
    const std::vector<int>* scoped_units() const override { return &lines_; }

private:
    std::vector<int> lines_;
};

// The job times of one line that holds `members` (engine element ids, as a
// unit constraint gets them) behind its pinned jobs:
//   first job:  startCleaning = startProduction = line.startDateTime
//   later job:  startCleaning = previous end
//               startProduction = startCleaning + cleanup(previous, this)
//   every job:  end = startProduction + duration
// Calls onJob(jobIndex, startCleaning, startProduction, end) in order, for
// the pinned jobs too, and returns the end time of the last job (kNoTime for
// an empty line). For a component of one's own that needs the times; the
// built-in ones read LineTimes.
template <typename F>
inline Minutes walkChain(const PackagingSchedule& schedule, int lineIndex,
                         const std::vector<int>& members, F&& onJob) {
    const Line& line = schedule.lines[lineIndex];  // never the pool
    Minutes previousEnd = kNoTime;
    int previousProduct = -1;
    const auto step = [&](int jobIndex) {
        const Job& job = schedule.jobs[jobIndex];
        Minutes startCleaning = line.startDateTime;
        Minutes startProduction = line.startDateTime;
        if (previousProduct >= 0) {
            startCleaning = previousEnd;
            // A pair with no cleanup entry throws, as in the full recompute.
            startProduction = startCleaning + ScoreCalculator::cleanupOrThrow(
                                                      schedule, previousProduct, job.productIndex);
        }
        previousEnd = startProduction + job.durationMinutes;
        previousProduct = job.productIndex;
        onJob(jobIndex, startCleaning, startProduction, previousEnd);
    };
    for (int i = 0; i < schedule.pinnedPrefixLen[lineIndex]; ++i) step(line.jobs[i]);
    for (const int element : members) step(schedule.engineToJob[element]);
    return previousEnd;
}

// A per-line component whose raw cost is read off the line's times
// (LineTimes): its cost() and its answer to a move preview are Cost::of()
// the times of the line.
template <typename Cost>
struct LineTimesConstraint : PerLineConstraint {
    using PerLineConstraint::PerLineConstraint;

    const char* shared_context_key() const override { return LineTimes::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<LineTimes>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        times_ = &optimaru::shared_context_as<LineTimes>(context);
    }
    void on_reset(const PackagingSchedule& schedule) override {
        PerLineConstraint::on_reset(schedule);
        times_->prepare(schedule);
    }

    double cost(const PackagingSchedule& schedule, int unit,
                const std::vector<int>& members) const override {
        if (isPool(schedule, unit)) return 0.0;
        return raw(schedule, unit, times_->holding(unit, members));
    }
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const PackagingSchedule& schedule, int unit,
                        const optimaru::ListPiece* pieces, int count, double& out) const override {
        out = isPool(schedule, unit) ? 0.0
                                     : raw(schedule, unit, times_->candidate(unit, pieces, count));
        return true;
    }

private:
    static double raw(const PackagingSchedule& schedule, int unit, const LineTimes::Times& times) {
        return static_cast<double>(Cost::of(schedule.lines[unit], times.state));
    }

    LineTimes* times_ = nullptr;
};

// The base of the two globals: a global constraint bound to LineTimes.
struct LineTimesGlobal : FpGlobalConstraint {
    using FpGlobalConstraint::FpGlobalConstraint;

    const char* shared_context_key() const override { return LineTimes::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<LineTimes>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        times_ = &optimaru::shared_context_as<LineTimes>(context);
    }

protected:
    LineTimes* times_ = nullptr;
};

}  // namespace detail

}  // namespace fp

#endif  // FP_SCORE_CONSTRAINT_COMMON_HPP
