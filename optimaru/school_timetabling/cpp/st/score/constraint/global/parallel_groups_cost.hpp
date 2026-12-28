#ifndef ST_SCORE_CONSTRAINT_GLOBAL_PARALLEL_GROUPS_COST_HPP
#define ST_SCORE_CONSTRAINT_GLOBAL_PARALLEL_GROUPS_COST_HPP

#include "st/score/constraint/global/global_constraint.hpp"

namespace st::canon {

// Sections of one parallel group at different times. Always 0: a group is merged into one lesson
// per weekly period. It is a component so that the catalog and the knobs cover it like any other;
// it stays hard (soft() throws).
struct ParallelGroupsCost final : MemberChangeGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ParallelGroupsCost(double weight = kDefaultWeight)
        : MemberChangeGlobalConstraint("parallelGroupsCost", weight, kDefaultLevel) {
        level_flippable = false;  // structural: merged lessons, never split
    }
    void reset(const Timetable& table, const std::vector<std::vector<int>>& /*members*/) override {
        detail::requirePrepared(table);
    }
    void on_member_changed(const Timetable& /*table*/, int /*unit*/,
                           const std::vector<int>& /*members*/, int /*entity*/,
                           bool /*joined*/) override {}
    double cost() const override { return 0.0; }
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const Timetable& /*table*/, int /*entity*/, int /*from*/,
                               int /*to*/) const override {
        return 0.0;
    }
    bool supports_batch_preview() const override { return true; }
    double batch_preview_cost(const Timetable& /*table*/, const optimaru::EntityMove* /*moves*/,
                              int /*count*/) const override {
        return 0.0;
    }
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_GLOBAL_PARALLEL_GROUPS_COST_HPP
