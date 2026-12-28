#ifndef ST_SCORE_CONSTRAINT_GLOBAL_UNASSIGNED_LESSONS_COST_HPP
#define ST_SCORE_CONSTRAINT_GLOBAL_UNASSIGNED_LESSONS_COST_HPP

#include "st/score/constraint/global/global_constraint.hpp"

namespace st::canon {

// The number of lessons without a slot. A global, because an unassigned lesson is in no unit.
//
// On soft the solver may leave lessons out (partial timetabling) and the weight is the price of
// one. Give it kSoftWeight then: at 1 a lesson would be dropped to save a single teacher gap.
struct UnassignedLessonsCost final : MemberChangeGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    // The recommended weight on soft, well above the other soft terms. Never applied by itself:
    // without a weight the constraint has kDefaultWeight on either level.
    static constexpr double kSoftWeight = 10000.0;

    explicit UnassignedLessonsCost(double weight = kDefaultWeight)
        : MemberChangeGlobalConstraint("unassignedLessonsCost", weight, kDefaultLevel) {}
    void reset(const Timetable& table,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(table);
        unassigned_ = static_cast<std::int64_t>(table.lessons.size());
        for (const std::vector<int>& members : members_per_unit)
            unassigned_ -= static_cast<std::int64_t>(members.size());
    }
    void on_member_changed(const Timetable& /*table*/, int /*unit*/,
                           const std::vector<int>& /*members*/, int /*entity*/,
                           bool joined) override {
        unassigned_ += joined ? -1 : 1;
    }
    double cost() const override { return static_cast<double>(unassigned_); }
    RawSource raw_source() const override { return {&unassigned_, 1}; }
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const Timetable& table, int entity, int from,
                               int to) const override {
        const optimaru::EntityMove move{entity, from, to};
        return batch_preview_cost(table, &move, 1);
    }
    bool supports_batch_preview() const override { return true; }
    double batch_preview_cost(const Timetable& /*table*/, const optimaru::EntityMove* moves,
                              int count) const override {
        std::int64_t unassigned = unassigned_;
        for (int i = 0; i < count; ++i)
            unassigned += (moves[i].to_unit < 0 ? 1 : 0) - (moves[i].from_unit < 0 ? 1 : 0);
        return static_cast<double>(unassigned);
    }

private:
    std::int64_t unassigned_ = 0;
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_GLOBAL_UNASSIGNED_LESSONS_COST_HPP
