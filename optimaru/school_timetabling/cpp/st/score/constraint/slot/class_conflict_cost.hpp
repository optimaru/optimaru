#ifndef ST_SCORE_CONSTRAINT_SLOT_CLASS_CONFLICT_COST_HPP
#define ST_SCORE_CONSTRAINT_SLOT_CLASS_CONFLICT_COST_HPP

#include "st/score/constraint/occupancy.hpp"

namespace st::canon {

// Pairs of one class's lessons at the same time: C(n, 2) per class and slot. A merged parallel
// group counts as one lesson.
struct ClassConflictCost final : SlotLoadConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ClassConflictCost(double weight = kDefaultWeight)
        : SlotLoadConstraint("classConflictCost", weight, kDefaultLevel) {}
    double cost(const Timetable& table, int /*unit*/,
                const std::vector<int>& members) const override {
        std::int64_t pairs = 0;
        for (std::size_t a = 0; a < members.size(); ++a) {
            const int classGroup = table.lessons[members[a]].classGroupId;
            for (std::size_t b = a + 1; b < members.size(); ++b) {
                if (table.lessons[members[b]].classGroupId == classGroup) ++pairs;
            }
        }
        return static_cast<double>(pairs);
    }
    double delta_cost(const Timetable& /*table*/, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        return static_cast<double>(
                occupancy().marginal(occupancy().classes(), unit, entity, pairsAmong));
    }
    double batch_delta_cost(const Timetable& /*table*/, int unit,
                            const std::vector<int>& /*members*/,
                            const optimaru::UnitBatch& batch) const override {
        return static_cast<double>(
                occupancy().batched(occupancy().classes(), unit, batch, pairsAmong));
    }
    const optimaru::ViolationSource* violation_source() const override {
        return &occupancy().classClashes();
    }

private:
    static std::int64_t pairsAmong(int /*owner*/, int lessons) {
        return ScoreCalculator::pairs(lessons);
    }
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_SLOT_CLASS_CONFLICT_COST_HPP
