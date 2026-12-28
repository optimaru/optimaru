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

// Bases of the five constraints. A unit is one engine list, a packaging line; its members are the
// movable jobs in production order, as engine element ids. The three costs per line are unit
// constraints. The cleaning conflicts pair jobs on different lines and a job may be in no list at
// all, so those two are globals with one total.
//
// Every component needs ScoreCalculator::prepare(schedule) to have run. A unit constraint reads the
// `members` it is given and not the schedule's own list: a move preview asks for a list the
// schedule does not hold yet. Do not read the derived fields of Job, which a search does not
// update: read LineTimes, one walk of a line for all components, or walk the line with
// detail::walkChain.

using DecomposedCalculator = optimaru::DecomposedObjective<PackagingSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<PackagingSchedule>;
using FpUnitConstraint = optimaru::UnitConstraint<PackagingSchedule>;
using FpGlobalConstraint = optimaru::GlobalConstraint<PackagingSchedule>;

namespace detail {

// Base of the constraints per line. It evaluates every line, an empty one included, and not the
// unassigned pool: that decides where the literal offset formula (clip = false) charges a raw 0.
// constraint_costs() reports the lines as "units".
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

// The job times of one line that holds `members` behind its pinned jobs:
//   first job:  startCleaning = startProduction = line.startDateTime
//   later job:  startCleaning = previous end
//               startProduction = startCleaning + cleanup(previous, this)
//   every job:  end = startProduction + duration
// Calls onJob(jobIndex, startCleaning, startProduction, end) in order, for the pinned jobs too, and
// returns the end of the last job (kNoTime for an empty line). For components of your own; the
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

// A constraint per line whose raw cost is Cost::of() the line's times, for cost() and for a move
// preview.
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

// Base of the two globals.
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
