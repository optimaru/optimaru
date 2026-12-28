#ifndef MNT_SCORE_CONSTRAINT_COMMON_HPP
#define MNT_SCORE_CONSTRAINT_COMMON_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <vector>

#include "mnt/model/domain.hpp"
#include "mnt/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/constraint/occupancy_grid.hpp"

namespace mnt {

// ---------------------------------------------------------------------------
// Plugin-style constraint components (the school-timetabling pattern)
// ---------------------------------------------------------------------------
// The six constraints of this use case, split into one small component each
// on the engine's DecomposedObjective. Every solve scores on an assembly of
// them: the default one (defaultConstraints()) or the caller's picks.
//
// Unit choice: with the assignment shape the calculator's unit is the VALUE,
// i.e. one composite crewDate — a (start date, crew) cell of the grid;
// members are the jobs placed there. Unassigned jobs (crewDate == -1) belong
// to no unit and so contribute nothing.
//
// The four date constraints are per-job terms of that cell and derive from
// PerJobConstraint below. The two pairwise constraints (crewConflictCost,
// tagConflictCost) compare jobs that share a crew or a tag on some DAY,
// which spans cells — two jobs of one crew starting on different dates sit
// in different units — so they are global. Each reads its total off a shared
// context that hears every change and counts the jobs on every (crew, day) or
// (tag, day): CrewDays and TagDays below. The solver's guided moves read the
// same two contexts.
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/adding-a-cost.md. The full recompute reads the same
// kDefaultWeight constants, so the default assembly scores bit-for-bit like
// ScoreCalculator::score. The soft weights (x 1 beforeIdealEndDateCost, x
// 1'000 tagConflictCost, x 1'000'000 afterIdealEndDateCost) are exactly these
// defaults, so re-pricing a term is a one-argument change.
//
// Every component requires ScoreCalculator::prepare(schedule) to have run
// (both solve() overloads call it).

using DecomposedCalculator = optimaru::DecomposedObjective<MaintenanceSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<MaintenanceSchedule>;
using MntUnitConstraint = optimaru::UnitConstraint<MaintenanceSchedule>;

namespace detail {

inline void requirePrepared(const MaintenanceSchedule& schedule) {
    if (!schedule.prepared) {
        throw std::logic_error(
                "mnt constraints require "
                "ScoreCalculator::prepare(schedule) first");
    }
}

// The [start, end) epoch-day interval a job occupies while placed in `unit`
// (a composite crewDate). end is exclusive.
struct JobDays {
    std::int64_t start;
    std::int64_t end;

    std::int64_t length() const { return end - start; }
    // The days both cover.
    std::int64_t shared(const JobDays& other) const {
        return std::max<std::int64_t>(0, std::min(end, other.end) - std::max(start, other.start));
    }
};
inline JobDays daysOf(const MaintenanceSchedule& schedule, int unit, int jobIndex) {
    const int dateIndex = schedule.dateIndexOf(unit);
    return {schedule.startDates[dateIndex],
            schedule.endDateFor(schedule.jobs[jobIndex].durationInDays, dateIndex)};
}

}  // namespace detail

// ---------------------------------------------------------------------------
// Per-job unit constraints
// ---------------------------------------------------------------------------
struct PerJobConstraint;

// Prices every per-job constraint of an assembly in one call per join or
// leave, with the job's dates looked up once: a compiled delta group
// (optimaru::UnitConstraintDeltaGroup). A new PerJobConstraint joins it by
// itself.
class JobDeltaGroup final : public optimaru::UnitConstraintDeltaGroup<MaintenanceSchedule> {
public:
    static constexpr const char* kKey = "mnt.job_deltas";

    void add(std::size_t index, const MntUnitConstraint& constraint) override;
    const std::vector<std::size_t>& indexes() const override { return indexes_; }
    // Days.
    bool has_integral_raw_deltas() const override { return true; }
    // A job's days cost the same before and after it moves.
    bool supports_change_preview() const override { return true; }
    void on_reset(const MaintenanceSchedule& /*schedule*/) override {}
    void evaluate(const MaintenanceSchedule& schedule, int unit, const std::vector<int>& members,
                  int entity, double* deltas) override;

private:
    std::vector<std::size_t> indexes_;
    std::vector<const PerJobConstraint*> constraints_;  // parallel to indexes_
};

// Shared base of the four date constraints: their cost is a sum of independent
// per-(job, cell) terms, so the subclass writes `jobCost` only and both the
// full re-cost and the exact O(1) delta follow from it.
struct PerJobConstraint : MntUnitConstraint {
    using MntUnitConstraint::MntUnitConstraint;

    // The days the job is charged for while it runs over `days`. Whole days,
    // so that every total stays exact.
    virtual std::int64_t jobCost(const Job& job, detail::JobDays days) const = 0;

    void on_reset(const MaintenanceSchedule& schedule) override {
        detail::requirePrepared(schedule);
    }
    double cost(const MaintenanceSchedule& schedule, int unit,
                const std::vector<int>& members) const override {
        double total = 0.0;
        for (int jobIndex : members) total += delta_cost(schedule, unit, members, jobIndex);
        return total;
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const MaintenanceSchedule& schedule, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return static_cast<double>(
                jobCost(schedule.jobs[entity], detail::daysOf(schedule, unit, entity)));
    }
    const char* delta_group_key() const override { return JobDeltaGroup::kKey; }
    std::unique_ptr<optimaru::UnitConstraintDeltaGroup<MaintenanceSchedule>> create_delta_group()
            const override {
        return std::make_unique<JobDeltaGroup>();
    }
};

inline void JobDeltaGroup::add(std::size_t index, const MntUnitConstraint& constraint) {
    const auto* perJob = dynamic_cast<const PerJobConstraint*>(&constraint);
    if (perJob == nullptr) {
        throw std::logic_error(constraint.name + ": the group " + kKey +
                               " takes constraints on PerJobConstraint only");
    }
    indexes_.push_back(index);
    constraints_.push_back(perJob);
}

inline void JobDeltaGroup::evaluate(const MaintenanceSchedule& schedule, int unit,
                                    const std::vector<int>& /*members*/, int entity,
                                    double* deltas) {
    const Job& job = schedule.jobs[entity];
    const detail::JobDays days = detail::daysOf(schedule, unit, entity);
    for (std::size_t k = 0; k < constraints_.size(); ++k) {
        deltas[indexes_[k]] = static_cast<double>(constraints_[k]->jobCost(job, days));
    }
}

// ---------------------------------------------------------------------------
// The jobs on every day, per crew and per tag
// ---------------------------------------------------------------------------
// A job joining or leaving a cell adds or removes, per day it covers, exactly
// as many overlapping pairs as there are other jobs on that (crew, day) or
// (tag, day), so both contexts keep their total of overlapping days move by
// move. Summed over the days, C(jobs on the day, 2) is the pairwise overlap
// because a job's days are contiguous.

// The jobs of each crew on each day; the overlap is crewConflictCost.
class CrewDays final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "mnt.crew_days";

    void resetOnce(const MaintenanceSchedule& schedule) {
        if (!claimReset()) return;
        detail::requirePrepared(schedule);
        schedule_ = &schedule;
        jobs_.reset(schedule.crewCount(), schedule.dayCount);
        overlap_ = 0;
        for (int job = 0; job < static_cast<int>(schedule.jobs.size()); ++job) {
            const int unit = schedule.jobs[job].crewDate;
            if (unit >= 0) on_member_changed(unit, job, /*joined=*/true);
        }
    }

    bool hears_member_changes() const override { return true; }
    void on_member_changed(int unit, int entity, bool joined) override {
        const detail::JobDays days = detail::daysOf(*schedule_, unit, entity);
        const int crew = schedule_->crewIndexOf(unit);
        const int first = static_cast<int>(days.start - schedule_->dayBase);
        const int end = static_cast<int>(days.end - schedule_->dayBase);
        overlap_ += joined ? jobs_.join(crew, first, end) : -jobs_.leave(crew, first, end);
    }

    const std::int64_t& overlap() const { return overlap_; }
    // The overlap with the job in unit `to` instead of `from` (-1 = in none).
    std::int64_t overlapAfter(int job, int from, int to) const {
        std::int64_t total = overlap_;
        detail::JobDays left{0, 0};
        if (from >= 0) {
            left = detail::daysOf(*schedule_, from, job);
            total -= others(schedule_->crewIndexOf(from), left) - left.length();
        }
        if (to >= 0) {
            const detail::JobDays joined = detail::daysOf(*schedule_, to, job);
            const int crew = schedule_->crewIndexOf(to);
            total += others(crew, joined);
            // The job itself is still counted on the days it has now.
            if (from >= 0 && crew == schedule_->crewIndexOf(from)) total -= joined.shared(left);
        }
        return total;
    }
    // No job of `crew` on any day of [first, end), counted from dayBase: a job
    // placed there adds no crewConflictCost.
    bool isFree(int crew, int first, int end) const { return jobs_.sum(crew, first, end) == 0; }

private:
    std::int64_t others(int crew, const detail::JobDays& days) const {
        return jobs_.sum(crew, static_cast<int>(days.start - schedule_->dayBase),
                         static_cast<int>(days.end - schedule_->dayBase));
    }

    const MaintenanceSchedule* schedule_ = nullptr;
    optimaru::OccupancyGrid jobs_;  // (crew, day) -> jobs covering it
    std::int64_t overlap_ = 0;      // summed pairwise overlap in days
};

// The jobs carrying each tag on each day; the overlap is tagConflictCost. It
// also keeps the set of hot cells: the (tag, day) pairs with two jobs or more,
// the ones that cost something, packed as tag * dayCount + (day - dayBase).
class TagDays final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "mnt.tag_days";

    void resetOnce(const MaintenanceSchedule& schedule) {
        if (!claimReset()) return;
        detail::requirePrepared(schedule);
        schedule_ = &schedule;
        const std::size_t cells = static_cast<std::size_t>(schedule.tagCount) * schedule.dayCount;
        jobs_.assign(cells, 0);
        hot_.clear();
        hotPlace_.assign(cells, -1);
        overlap_ = 0;
        for (int job = 0; job < static_cast<int>(schedule.jobs.size()); ++job) {
            const int unit = schedule.jobs[job].crewDate;
            if (unit >= 0) on_member_changed(unit, job, /*joined=*/true);
        }
    }

    bool hears_member_changes() const override { return true; }
    void on_member_changed(int unit, int entity, bool joined) override {
        const std::vector<int>& tags = schedule_->jobs[entity].tagIds;
        if (tags.empty()) return;
        const detail::JobDays days = detail::daysOf(*schedule_, unit, entity);
        const int first = static_cast<int>(days.start - schedule_->dayBase);
        const int end = static_cast<int>(days.end - schedule_->dayBase);
        for (int tag : tags) {
            const int row = tag * schedule_->dayCount;
            if (joined) {
                join(row + first, row + end);
            } else {
                leave(row + first, row + end);
            }
        }
    }

    const std::int64_t& overlap() const { return overlap_; }
    // The overlap with the job in unit `to` instead of `from` (-1 = in none).
    std::int64_t overlapAfter(int job, int from, int to) const {
        const std::vector<int>& tags = schedule_->jobs[job].tagIds;
        if (tags.empty()) return overlap_;
        const detail::JobDays left =
                from >= 0 ? detail::daysOf(*schedule_, from, job) : detail::JobDays{0, 0};
        const detail::JobDays joined =
                to >= 0 ? detail::daysOf(*schedule_, to, job) : detail::JobDays{0, 0};
        // Per tag, the job itself is counted on the days it has now.
        std::int64_t total = overlap_ + static_cast<std::int64_t>(tags.size()) *
                                                (left.length() - joined.shared(left));
        for (int tag : tags) total += counted(tag, joined) - counted(tag, left);
        return total;
    }
    // Every hot cell, in no particular order.
    const std::vector<int>& hotCells() const { return hot_; }

private:
    std::int64_t counted(int tag, const detail::JobDays& days) const {
        const int* const row =
                jobs_.data() + static_cast<std::ptrdiff_t>(tag) * schedule_->dayCount;
        std::int64_t total = 0;
        for (std::int64_t day = days.start; day < days.end; ++day) {
            total += row[day - schedule_->dayBase];
        }
        return total;
    }
    // Both count the run in one plain pass and look for the cells that turned
    // hot, or stopped being hot, only when there is one: often there is none.
    void join(int first, int end) {
        int* const jobs = jobs_.data();
        std::int64_t others = 0;
        int turned = 0;
        for (int cell = first; cell < end; ++cell) {
            others += jobs[cell];
            turned |= static_cast<int>(jobs[cell] == 1);
            ++jobs[cell];
        }
        overlap_ += others;
        if (turned == 0) return;
        for (int cell = first; cell < end; ++cell) {
            if (jobs[cell] == 2) addHot(cell);
        }
    }
    void leave(int first, int end) {
        int* const jobs = jobs_.data();
        std::int64_t others = 0;
        int turned = 0;
        for (int cell = first; cell < end; ++cell) {
            --jobs[cell];
            others += jobs[cell];
            turned |= static_cast<int>(jobs[cell] == 1);
        }
        overlap_ -= others;
        if (turned == 0) return;
        for (int cell = first; cell < end; ++cell) {
            if (jobs[cell] == 1) removeHot(cell);
        }
    }
    void addHot(int cell) {
        hotPlace_[cell] = static_cast<int>(hot_.size());
        hot_.push_back(cell);
    }
    void removeHot(int cell) {
        const int place = hotPlace_[cell];
        const int moved = hot_.back();
        hot_[place] = moved;
        hotPlace_[moved] = place;
        hot_.pop_back();
        hotPlace_[cell] = -1;
    }

    const MaintenanceSchedule* schedule_ = nullptr;
    std::vector<int> jobs_;      // (tag, day) -> jobs covering it
    std::int64_t overlap_ = 0;   // summed pairwise overlap in shared-tag days
    std::vector<int> hot_;       // the hot cells
    std::vector<int> hotPlace_;  // per cell: where it stands in hot_, -1 = not hot
};

// A global whose raw cost is the overlap one of the two contexts keeps.
template <typename Days>
struct DayOverlapConstraint : optimaru::ContextGlobalConstraint<MaintenanceSchedule, Days> {
    using optimaru::ContextGlobalConstraint<MaintenanceSchedule, Days>::ContextGlobalConstraint;

    using RawSource = typename optimaru::GlobalConstraint<MaintenanceSchedule>::RawSource;
    RawSource raw_source() const override { return {&this->context().overlap(), 1}; }
    double cost() const override { return static_cast<double>(this->context().overlap()); }
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const MaintenanceSchedule& /*schedule*/, int entity, int from_unit,
                               int to_unit) const override {
        return static_cast<double>(this->context().overlapAfter(entity, from_unit, to_unit));
    }
};

}  // namespace mnt

#endif  // MNT_SCORE_CONSTRAINT_COMMON_HPP
