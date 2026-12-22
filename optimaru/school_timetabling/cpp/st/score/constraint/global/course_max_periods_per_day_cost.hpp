#ifndef ST_SCORE_CONSTRAINT_GLOBAL_COURSE_MAX_PERIODS_PER_DAY_COST_HPP
#define ST_SCORE_CONSTRAINT_GLOBAL_COURSE_MAX_PERIODS_PER_DAY_COST_HPP

#include "st/score/constraint/global/global_constraint.hpp"
#include "st/score/constraint/occupancy.hpp"

namespace st::canon {

// courseMaxPeriodsPerDayCost — hard, weight 1. Raw cost = sum over
// (courseKey, day) of max(0, lessons that day - the course's daily cap
// max_periods_per_day), so 0 = no course exceeds its daily cap.
struct CourseMaxPeriodsPerDayCost final : MemberChangeGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit CourseMaxPeriodsPerDayCost(double weight = kDefaultWeight)
        : MemberChangeGlobalConstraint("courseMaxPeriodsPerDayCost", weight, kDefaultLevel) {}
    void reset(const Timetable& table,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(table);
        dayCount_ = table.dayCount;
        // Dense projections, so the per-event path never strides the Lesson
        // structs: lesson -> course, slot -> day, course -> daily limit.
        const int lessonCount = static_cast<int>(table.lessons.size());
        courseOf_.resize(lessonCount);
        for (int i = 0; i < lessonCount; ++i) courseOf_[i] = table.lessons[i].courseKey;
        dayOfSlot_.assign(table.dayOfSlot.begin(), table.dayOfSlot.end());
        limit_.assign(table.courseDailyLimit.begin(), table.courseDailyLimit.end());
        count_.assign(static_cast<std::size_t>(table.courseCount) * table.dayCount, 0);
        total_ = 0;
        lessonsOf_.assign(static_cast<std::size_t>(table.courseCount), {});
        for (int i = 0; i < lessonCount; ++i) lessonsOf_[courseOf_[i]].push_back(i);
        slotOf_.assign(table.lessons.size(), -1);
        crowdedDays_.reset(table, OwnerViolations::Place::Day, slotOf_, lessonsOf_);
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            for (int entity : members_per_unit[unit])
                apply(static_cast<int>(unit), entity, /*joined=*/true);
        }
    }
    void on_member_changed(const Timetable& /*table*/, int unit,
                           const std::vector<int>& /*members*/, int entity, bool joined) override {
        apply(unit, entity, joined);
    }
    double cost() const override { return static_cast<double>(total_); }
    RawSource raw_source() const override { return {&total_, 1}; }
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const Timetable& table, int entity, int from,
                               int to) const override {
        const optimaru::EntityMove move{entity, from, to};
        return batch_preview_cost(table, &move, 1);
    }
    bool supports_batch_preview() const override { return true; }
    double batch_preview_cost(const Timetable& /*table*/, const optimaru::EntityMove* moves,
                              int count) const override {
        changes_.clear();
        for (int i = 0; i < count; ++i) {
            const int course = courseOf_[moves[i].entity];
            if (moves[i].from_unit >= 0) note(course, dayOfSlot_[moves[i].from_unit], -1);
            if (moves[i].to_unit >= 0) note(course, dayOfSlot_[moves[i].to_unit], +1);
        }
        std::int64_t total = total_;
        for (const DayChange& change : changes_)
            total += excess(change.course, countOn(change.course, change.day) + change.lessons) -
                     excess(change.course, countOn(change.course, change.day));
        return static_cast<double>(total);
    }
    const optimaru::ViolationSource* violation_source() const override { return &crowdedDays_; }

private:
    // By how many lessons a day of a course grows in a preview.
    struct DayChange {
        int course;
        int day;
        int lessons;
    };
    void note(int course, int day, int lessons) const {
        for (DayChange& change : changes_) {
            if (change.course != course || change.day != day) continue;
            change.lessons += lessons;
            return;
        }
        changes_.push_back({course, day, lessons});
    }
    std::int64_t excess(int course, int lessons) const {
        return ScoreCalculator::max0(lessons - limit_[course]);
    }
    int countOn(int course, int day) const {
        return count_[static_cast<std::size_t>(course) * dayCount_ + day];
    }
    void apply(int unit, int entity, bool joined) {
        if (joined) {
            slotOf_[entity] = unit;
        } else if (slotOf_[entity] == unit) {
            slotOf_[entity] = -1;
        }
        const int course = courseOf_[entity];
        const int day = dayOfSlot_[unit];
        int& count = count_[static_cast<std::size_t>(course) * dayCount_ + day];
        const int next = count + (joined ? 1 : -1);
        total_ += excess(course, next) - excess(course, count);
        count = next;
        crowdedDays_.set(course, day, next > limit_[course]);
    }
    int dayCount_ = 0;
    std::vector<std::int32_t> courseOf_;   // lesson -> courseKey
    std::vector<std::int32_t> dayOfSlot_;  // slot -> day
    std::vector<std::int32_t> limit_;      // courseKey -> daily limit
    std::vector<int> count_;               // (courseKey, day) -> assigned lessons
    std::int64_t total_ = 0;
    std::vector<std::vector<int>> lessonsOf_;  // courseKey -> its lessons
    std::vector<int> slotOf_;                  // lesson -> slot (-1 = unassigned)
    OwnerViolations crowdedDays_;
    mutable std::vector<DayChange> changes_;
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_GLOBAL_COURSE_MAX_PERIODS_PER_DAY_COST_HPP
