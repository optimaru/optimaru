#ifndef ST_CONSTRAINTS_TEACHER_TEACHER_MASK_HUB_HPP
#define ST_CONSTRAINTS_TEACHER_TEACHER_MASK_HUB_HPP

#include "st/model/bit_ops.hpp"
#include "st/constraints/global/global_constraint.hpp"

namespace st::canon {

// Shared projection of the per-(teacher, day) mask family
// (teacherMaxPeriodsCost, teacherMaxConsecutivePeriodsCost, teacherGapCost,
// teacherWorkdayCost, teacherFreeDayCost):
// ONE occupancy/busy-mask table with every family metric folded per flip —
// exactly the monolithic setTeacherDayMask. It is the family's shared
// context (key kTeacherMaskKey): the calculator owns one per assembly, every
// family member of that calculator reads it, and it hears each join and
// leave once itself (hears_member_changes), however many members — repeats
// included — read it.
inline constexpr const char* kTeacherMaskKey = "st.teacher-mask";

class TeacherMaskHub final : public optimaru::SharedConstraintContext {
public:
    enum Metric {
        kMaxPeriods = 0,             // teacherMaxPeriodsCost: daily + weekly
        kMaxConsecutivePeriods = 1,  // teacherMaxConsecutivePeriodsCost
        kGap = 2,                    // teacherGapCost
        kWorkday = 3,                // teacherWorkdayCost
        kFreeDay = 4,                // teacherFreeDayCost
        kMetricCount = 5
    };

    // Rebuilt once per calculator reset, by the first member reset.
    void reset(const Timetable& table, const std::vector<std::vector<int>>& members_per_unit) {
        if (resetGeneration_ == generation) return;
        resetGeneration_ = generation;
        masks_.reset(table.teacherCount, table.slotCount(), table.dayCount);
        week_.assign(table.teacherCount, 0);
        totals_.fill(0);
        // Dense per-teacher limit rows: one cache line instead of four
        // scattered vector reads per mask flip.
        limits_.resize(table.teacherCount);
        for (int teacher = 0; teacher < table.teacherCount; ++teacher) {
            limits_[teacher] = {table.teacherMaxPerDay[teacher], table.teacherMaxPerWeek[teacher],
                                table.teacherMaxConsecutive[teacher],
                                table.teacherPreferredFreeDays[teacher]};
        }
        // Flat (day, period-bit) slot projection and per-lesson teacher
        // lists, so the per-event path never strides the Lesson structs.
        const int slotCount = table.slotCount();
        slotDay_.resize(slotCount);
        slotBit_.resize(slotCount);
        for (int slot = 0; slot < slotCount; ++slot) {
            slotDay_[slot] = table.dayOfSlot[slot];
            slotBit_[slot] = detail::periodBit(table, slot);
        }
        const int lessonCount = static_cast<int>(table.lessons.size());
        teacherOff_.assign(lessonCount + 1, 0);
        teacherIds_.clear();
        for (int i = 0; i < lessonCount; ++i) {
            for (int teacher : table.lessons[i].teachers) teacherIds_.push_back(teacher);
            teacherOff_[i + 1] = static_cast<int>(teacherIds_.size());
        }
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            for (int entity : members_per_unit[unit])
                applyLesson(static_cast<int>(unit), entity, /*joined=*/true);
        }
    }

    bool hears_member_changes() const override { return true; }
    void on_member_changed(int unit, int entity, bool joined) override {
        applyLesson(unit, entity, joined);
    }

    std::int64_t total(Metric metric) const { return totals_[metric]; }

private:
    void applyLesson(int slot, int entity, bool joined) {
        const int day = slotDay_[slot];
        const std::uint16_t bit = slotBit_[slot];
        for (int k = teacherOff_[entity]; k < teacherOff_[entity + 1]; ++k) {
            const int teacher = teacherIds_[k];
            masks_.apply(teacher, slot, day, bit, joined,
                         [&](std::uint16_t oldMask, std::uint16_t newMask) {
                             maskChanged(teacher, day, oldMask, newMask);
                         });
        }
    }

    // One (teacher, day) busy-mask flip -> every family metric, the
    // monolithic setTeacherDayMask fold (subscription-independent: the
    // unused totals are never read).
    void maskChanged(int teacher, int day, std::uint16_t oldMask, std::uint16_t newMask) {
        const TeacherLimits& limits = limits_[teacher];
        const int oldBusy = st::bits::popcount(oldMask);
        const int newBusy = st::bits::popcount(newMask);
        totals_[kMaxPeriods] += ScoreCalculator::max0(newBusy - limits.maxPerDay) -
                                ScoreCalculator::max0(oldBusy - limits.maxPerDay);
        totals_[kMaxConsecutivePeriods] +=
                ScoreCalculator::runExcessOf(newMask, limits.maxConsecutive) -
                ScoreCalculator::runExcessOf(oldMask, limits.maxConsecutive);
        totals_[kGap] += ScoreCalculator::gapOf(newMask) - ScoreCalculator::gapOf(oldMask);
        const int workdayDelta = (newMask != 0 ? 1 : 0) - (oldMask != 0 ? 1 : 0);
        totals_[kWorkday] += workdayDelta;
        if ((limits.preferredFreeDays & (1U << day)) != 0) totals_[kFreeDay] += workdayDelta;

        const int oldWeek = week_[teacher];
        const int newWeek = oldWeek + newBusy - oldBusy;
        week_[teacher] = newWeek;
        if (limits.maxPerWeek >= 0) {
            totals_[kMaxPeriods] += ScoreCalculator::max0(newWeek - limits.maxPerWeek) -
                                    ScoreCalculator::max0(oldWeek - limits.maxPerWeek);
        }
    }

    struct TeacherLimits {
        int maxPerDay;
        int maxPerWeek;
        int maxConsecutive;
        unsigned preferredFreeDays;
    };

    detail::OwnerDayMasks masks_;
    std::vector<int> week_;  // teacher -> weekly distinct busy periods
    std::vector<TeacherLimits> limits_;
    std::vector<std::int32_t> slotDay_;
    std::vector<std::uint16_t> slotBit_;
    std::vector<int> teacherOff_;
    std::vector<std::int32_t> teacherIds_;
    std::array<std::int64_t, kMetricCount> totals_{};
    std::uint64_t resetGeneration_ = ~std::uint64_t{0};
};

// Shared base of the mask family: reads one metric total of the hub, which
// hears every change itself, so the calculator notifies the member of none
// (notified_through_context). The level is the member's kDefaultLevel (the
// knobs re-state it per instance).
struct TeacherDayMaskConstraint : optimaru::GlobalConstraint<Timetable> {
    TeacherDayMaskConstraint(std::string constraint_name, double constraintWeight,
                             optimaru::Level constraintLevel, TeacherMaskHub::Metric metric)
        : optimaru::GlobalConstraint<Timetable>(std::move(constraint_name), constraintWeight,
                                                constraintLevel),
          metric_(metric) {}
    // A copy would read the hub of the calculator the original was added to.
    TeacherDayMaskConstraint(const TeacherDayMaskConstraint&) = delete;
    TeacherDayMaskConstraint& operator=(const TeacherDayMaskConstraint&) = delete;

    const char* shared_context_key() const override { return kTeacherMaskKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TeacherMaskHub>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        hub_ = static_cast<TeacherMaskHub*>(&context);
    }
    bool notified_through_context() const override { return true; }

    void reset(const Timetable& table,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(table);
        hub_->reset(table, members_per_unit);
    }
    // Unreachable: the hub hears the changes (notified_through_context).
    void on_unit_changed(const Timetable& /*table*/, int /*unit*/,
                         const std::vector<int>& /*members*/) override {
        throw std::logic_error(name + ": on_unit_changed is unreachable (the hub hears changes)");
    }
    double cost() const override { return static_cast<double>(hub_->total(metric_)); }

private:
    TeacherMaskHub::Metric metric_;
    TeacherMaskHub* hub_ = nullptr;  // the calculator's, bound when added
};

}  // namespace st::canon

#endif  // ST_CONSTRAINTS_TEACHER_TEACHER_MASK_HUB_HPP
