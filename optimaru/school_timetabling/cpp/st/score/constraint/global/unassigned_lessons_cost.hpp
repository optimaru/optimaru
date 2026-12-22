#ifndef ST_SCORE_CONSTRAINT_GLOBAL_UNASSIGNED_LESSONS_COST_HPP
#define ST_SCORE_CONSTRAINT_GLOBAL_UNASSIGNED_LESSONS_COST_HPP

#include "st/score/constraint/global/global_constraint.hpp"

namespace st::canon {

// unassignedLessonsCost — hard, weight 1. Raw cost = the number of lessons
// without a slot (slot == -1), so 0 = every weekly period of every course is
// placed. Global because an unassigned lesson belongs to no unit (the es
// UnassignedShiftCost pattern).
//
// Demoted to soft it turns the search into partial timetabling (the CP-SAT
// reference's relaxed weekly-period counts): the solver then adds unassign /
// re-assign moves, and the weight is the price of one unplaced period. Give
// it kSoftWeight then — well above the other soft terms, so every period
// that fits is placed; at the hard default 1 a lesson would be dropped to
// save a single teacher gap.
struct UnassignedLessonsCost final : MemberChangeGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    // The documented weight of this constraint demoted to soft (partial
    // timetabling, the server's allow_partial): what the CP-SAT reference and
    // the server always charged per unplaced period. Not applied by itself —
    // weight=None keeps kDefaultWeight on either level.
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
