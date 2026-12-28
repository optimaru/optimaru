#ifndef ST_SCORE_CONSTRAINT_SLOT_NON_PREFERRED_PERIOD_COST_HPP
#define ST_SCORE_CONSTRAINT_SLOT_NON_PREFERRED_PERIOD_COST_HPP

#include "st/score/constraint/common.hpp"

namespace st::canon {

// Lessons outside their subject's preferred periods. Per slot: the preference units of its lessons
// that have preferred periods without this one.
struct NonPreferredPeriodCost final : CanonUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit NonPreferredPeriodCost(double weight = kDefaultWeight)
        : CanonUnitConstraint("nonPreferredPeriodCost", weight, kDefaultLevel) {}
    void on_reset(const Timetable& table) override { detail::requirePrepared(table); }
    double cost(const Timetable& table, int unit, const std::vector<int>& members) const override {
        const std::uint16_t bit = detail::periodBit(table, unit);
        std::int64_t hits = 0;
        for (int i : members) {
            for (const auto& [avoided, preferred] : table.lessons[i].preferenceUnits) {
                (void)avoided;
                if (preferred != 0 && (preferred & bit) == 0) ++hits;
            }
        }
        return static_cast<double>(hits);
    }
    bool sums_member_facts() const override { return true; }
    double delta_cost(const Timetable& table, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        const std::uint16_t bit = detail::periodBit(table, unit);
        std::int64_t hits = 0;
        for (const auto& [avoided, preferred] : table.lessons[entity].preferenceUnits) {
            (void)avoided;
            if (preferred != 0 && (preferred & bit) == 0) ++hits;
        }
        return static_cast<double>(hits);
    }
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_SLOT_NON_PREFERRED_PERIOD_COST_HPP
