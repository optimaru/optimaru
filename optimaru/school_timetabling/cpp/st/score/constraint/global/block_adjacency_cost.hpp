#ifndef ST_SCORE_CONSTRAINT_GLOBAL_BLOCK_ADJACENCY_COST_HPP
#define ST_SCORE_CONSTRAINT_GLOBAL_BLOCK_ADJACENCY_COST_HPP

#include "st/score/constraint/global/global_constraint.hpp"
#include "st/score/constraint/occupancy.hpp"

namespace st::canon {

// Broken blocks. Per block with k assigned lessons: (k - 1) minus the pairs of consecutive periods
// on one day, plus one per missing lesson while 0 < k < block size
// (ScoreCalculator::blockViolation). A change recomputes the moved lesson's block from this
// component's own copy of the slots, because the solution already holds the new slot when the leave
// arrives.
struct BlockAdjacencyCost final : MemberChangeGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit BlockAdjacencyCost(double weight = kDefaultWeight)
        : MemberChangeGlobalConstraint("blockAdjacencyCost", weight, kDefaultLevel) {}
    void reset(const Timetable& table,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(table);
        slotOf_.assign(table.lessons.size(), -1);
        groupOf_.resize(table.lessons.size());
        for (std::size_t i = 0; i < table.lessons.size(); ++i)
            groupOf_[i] = table.lessons[i].blockGroup;
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            for (int entity : members_per_unit[unit]) slotOf_[entity] = static_cast<int>(unit);
        }
        violation_.assign(table.blockGroupCount, 0);
        broken_.reset(table, OwnerViolations::Place::Week, slotOf_, table.blockMembers);
        total_ = 0;
        for (int group = 0; group < table.blockGroupCount; ++group) refresh(table, group);
    }
    void on_member_changed(const Timetable& table, int unit, const std::vector<int>& /*members*/,
                           int entity, bool joined) override {
        slotOf_[entity] = joined ? unit : -1;
        const int group = groupOf_[entity];
        if (group >= 0) refresh(table, group);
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
    double batch_preview_cost(const Timetable& table, const optimaru::EntityMove* moves,
                              int count) const override {
        std::int64_t total = total_;
        for (int i = 0; i < count; ++i) {
            const int group = groupOf_[moves[i].entity];
            if (group < 0) continue;
            // Each block once, at the first of its moved lessons.
            bool first = true;
            for (int j = 0; j < i && first; ++j) first = groupOf_[moves[j].entity] != group;
            if (first) total += violationOf(table, group, moves, count) - violation_[group];
        }
        return static_cast<double>(total);
    }
    const optimaru::ViolationSource* violation_source() const override { return &broken_; }

private:
    // The block's cost once the moves are made.
    std::int64_t violationOf(const Timetable& table, int group, const optimaru::EntityMove* moves,
                             int count) const {
        scratch_.clear();
        for (int i : table.blockMembers[group]) {
            int slot = slotOf_[i];
            for (int k = 0; k < count; ++k) {
                if (moves[k].entity == i) slot = moves[k].to_unit;
            }
            if (slot >= 0) {
                scratch_.emplace_back(table.dayOfSlot[slot], table.periodOfSlot[slot]);
            }
        }
        return ScoreCalculator::blockViolation(scratch_, table.blockMembers[group].size());
    }
    void refresh(const Timetable& table, int group) {
        const std::int64_t violation = violationOf(table, group, nullptr, 0);
        total_ += violation - violation_[group];
        violation_[group] = violation;
        broken_.set(group, 0, violation > 0);
    }
    std::vector<int> slotOf_;              // lesson -> slot (-1 = unassigned)
    std::vector<std::int32_t> groupOf_;    // lesson -> block group (-1 = none)
    std::vector<std::int64_t> violation_;  // current raw cost per group
    mutable std::vector<std::pair<int, int>> scratch_;
    OwnerViolations broken_;
    std::int64_t total_ = 0;
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_GLOBAL_BLOCK_ADJACENCY_COST_HPP
