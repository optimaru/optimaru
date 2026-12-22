#ifndef FP_SCORE_CONSTRAINT_UNASSIGNED_JOBS_COST_HPP
#define FP_SCORE_CONSTRAINT_UNASSIGNED_JOBS_COST_HPP

#include "fp/score/constraint/common.hpp"

namespace fp {

// Medium, weight 1: unassignedJobsCost — the production minutes of every job
// that is on no packaging LINE, so dropping a long job hurts more than
// dropping a short one. Raw cost (one global total) = the summed
// durationMinutes of the jobs in the unassigned pool or in no list at all,
// so 0 = every job is on a line. The exponent shapes that total.
//
// The weight is in MEDIUM units (kMediumFold in domain.hpp folds medium into
// the engine's soft level as `medium * 10^10`); hard() makes it 1 hard per
// minute, soft() 1 soft per minute (outside the fold), and an explicit weight
// is in units of the level in effect (medium by default).
//
// Global rather than a unit constraint on the pool list, even though this domain
// models the unassigned pool as one extra list: a job can also be in NO list
// at all (that is the state a solution starts in, before the construction
// heuristic runs), and the full recompute counts it exactly the same way. "Not on a line" is
// therefore the condition, and it is not a property of any single unit.
//
// It keeps the minutes each line produces, read off the line's shared walk
// (detail::LineTimes), so a touched list costs one subtraction.
struct UnassignedJobsCost final : detail::LineTimesGlobal {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit UnassignedJobsCost(double weight = kDefaultWeight)
        : detail::LineTimesGlobal("unassignedJobsCost", weight, kDefaultLevel) {}

    void reset(const PackagingSchedule& schedule,
               const std::vector<std::vector<int>>& /*members_per_unit*/) override {
        times_->prepare(schedule);
        notOnLines_ = 0;
        for (const Job& job : schedule.jobs) notOnLines_ += job.durationMinutes;
        perLine_.assign(static_cast<std::size_t>(schedule.lineCount()), 0);
        for (int line = 0; line < schedule.lineCount(); ++line) take(line);
    }
    void on_unit_changed(const PackagingSchedule& schedule, int unit,
                         const std::vector<int>& /*members*/) override {
        if (!detail::isPool(schedule, unit)) take(unit);  // the pool is "not on a line"
    }
    double cost() const override { return static_cast<double>(notOnLines_); }

    // A move preview: the candidate lines' minutes in place of their current
    // ones.
    bool supports_preview() const override { return true; }
    double preview_cost(const PackagingSchedule& schedule, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        return with(schedule, changes, count, [&](const optimaru::PreviewedUnit& change) {
            return times_->holding(change.unit, *change.members).state.minutes;
        });
    }
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_preview_cost(const PackagingSchedule& schedule,
                                const optimaru::PreviewedUnit* changes, int count,
                                double& out) const override {
        out = with(schedule, changes, count, [&](const optimaru::PreviewedUnit& change) {
            return times_->candidate(change.unit, change.pieces, change.piece_count).state.minutes;
        });
        return true;
    }

private:
    void take(int line) {
        const std::int64_t minutes = times_->current(line).state.minutes;
        notOnLines_ -= minutes - perLine_[line];
        perLine_[line] = minutes;
    }
    template <typename MinutesOf>
    double with(const PackagingSchedule& schedule, const optimaru::PreviewedUnit* changes,
                int count, MinutesOf&& minutesOf) const {
        std::int64_t total = notOnLines_;
        for (int i = 0; i < count; ++i) {
            if (detail::isPool(schedule, changes[i].unit)) continue;
            total -= minutesOf(changes[i]) - perLine_[changes[i].unit];
        }
        return static_cast<double>(total);
    }

    std::int64_t notOnLines_ = 0;
    std::vector<std::int64_t> perLine_;  // minutes each line produces
};

}  // namespace fp

#endif  // FP_SCORE_CONSTRAINT_UNASSIGNED_JOBS_COST_HPP
