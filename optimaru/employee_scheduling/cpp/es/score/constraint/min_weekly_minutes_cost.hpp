#ifndef ES_SCORE_CONSTRAINT_MIN_WEEKLY_MINUTES_COST_HPP
#define ES_SCORE_CONSTRAINT_MIN_WEEKLY_MINUTES_COST_HPP

#include "es/score/constraint/weekly_minutes_constraint.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// Soft, weight 1: minWeeklyMinutesCost. Raw cost per employee = the
// shortfall in minutes below `minutes` (default 480) in EVERY calendar week of
// the horizon (guaranteed-hours semantics — an idle week costs the full
// threshold), so 0 = every week reaches it. weekAnchor aligns the weeks as in
// MaxWeeklyMinutesCost. A week holding only pinned shifts is skipped.
struct MinWeeklyMinutesCost final : WeeklyMinutesConstraint, DescribesRow {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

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
