#ifndef ST_SCORE_CONSTRAINT_SLOT_DISALLOWED_SLOT_COST_HPP
#define ST_SCORE_CONSTRAINT_SLOT_DISALLOWED_SLOT_COST_HPP

#include "st/score/constraint/occupancy.hpp"

namespace st::canon {

// Lessons on a slot their allowedSlot table forbids (forbidden slots, teacher and class
// unavailability). Per slot: the number of such lessons.
struct DisallowedSlotCost final : SlotLoadConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit DisallowedSlotCost(double weight = kDefaultWeight)
        : SlotLoadConstraint("disallowedSlotCost", weight, kDefaultLevel) {}
    double cost(const Timetable& table, int unit, const std::vector<int>& members) const override {
        std::int64_t hits = 0;
        for (int i : members) {
            if (table.lessons[i].allowedSlot[unit] == 0) ++hits;
        }
        return static_cast<double>(hits);
    }
    bool sums_member_facts() const override { return true; }
    double delta_cost(const Timetable& table, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        return table.lessons[entity].allowedSlot[unit] == 0 ? 1.0 : 0.0;
    }
    const optimaru::ViolationSource* violation_source() const override {
        return &occupancy().misplacedLessons();
    }
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_SLOT_DISALLOWED_SLOT_COST_HPP
