#ifndef ES_SCORE_CONSTRAINT_MAX_WEEKLY_MINUTES_COST_HPP
#define ES_SCORE_CONSTRAINT_MAX_WEEKLY_MINUTES_COST_HPP

#include "es/score/constraint/weekly_minutes_constraint.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// The assigned minutes beyond `minutes` (default 2400 = 40 hours) in each calendar week. weekAnchor
// is any day that starts a week. A week of pinned shifts only is skipped.
struct MaxWeeklyMinutesCost final : WeeklyMinutesConstraint, DescribesRow {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<MaxWeeklyMinutesCost> from(const Params& params) {
        return std::make_unique<MaxWeeklyMinutesCost>(kDefaultWeight,
                                                      params.get("minutes", Minutes{40 * 60}),
                                                      params.get("week_anchor", 0));
    }

    explicit MaxWeeklyMinutesCost(double weight = kDefaultWeight, Minutes minutes = 40 * 60,
                                  int weekAnchor = 0)
        : WeeklyMinutesConstraint("maxWeeklyMinutesCost", weight, kDefaultLevel, minutes,
                                  weekAnchor) {}
    double weekCost(std::int64_t t) const override {
        return t > threshold_ ? static_cast<double>(t - threshold_) : 0.0;
    }
    void describe_row(const EmployeeSchedule& /*schedule*/, int /*unit*/, int horizon,
                      RowRules& rules) const override {
        describe_weeks(horizon, 0, threshold_, rules);
    }
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_MAX_WEEKLY_MINUTES_COST_HPP
