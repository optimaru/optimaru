#ifndef ES_SCORE_CONSTRAINT_MIN_WEEKLY_MINUTES_COST_HPP
#define ES_SCORE_CONSTRAINT_MIN_WEEKLY_MINUTES_COST_HPP

#include "es/score/constraint/weekly_minutes_constraint.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// The minutes missing to `minutes` (default 480) in every calendar week of the schedule; a week
// without work costs all of them. weekAnchor as in MaxWeeklyMinutesCost. A week of pinned shifts
// only is skipped.
struct MinWeeklyMinutesCost final : WeeklyMinutesConstraint, DescribesRow {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<MinWeeklyMinutesCost> from(const Params& params) {
        return std::make_unique<MinWeeklyMinutesCost>(kDefaultWeight,
                                                      params.get("minutes", Minutes{8 * 60}),
                                                      params.get("week_anchor", 0));
    }

    explicit MinWeeklyMinutesCost(double weight = kDefaultWeight, Minutes minutes = 8 * 60,
                                  int weekAnchor = 0)
        : WeeklyMinutesConstraint("minWeeklyMinutesCost", weight, kDefaultLevel, minutes,
                                  weekAnchor) {}
    double weekCost(std::int64_t t) const override {
        return t < threshold_ ? static_cast<double>(threshold_ - t) : 0.0;
    }
    void describe_row(const EmployeeSchedule& /*schedule*/, int /*unit*/, int horizon,
                      RowRules& rules) const override {
        describe_weeks(horizon, threshold_, RowRules::kNoMax, rules);
    }
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_MIN_WEEKLY_MINUTES_COST_HPP
