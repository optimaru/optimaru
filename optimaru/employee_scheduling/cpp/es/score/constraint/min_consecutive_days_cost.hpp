#ifndef ES_SCORE_CONSTRAINT_MIN_CONSECUTIVE_DAYS_COST_HPP
#define ES_SCORE_CONSTRAINT_MIN_CONSECUTIVE_DAYS_COST_HPP

#include "es/score/constraint/day_presence_constraint.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// Soft, weight 1: minConsecutiveDaysCost. Raw cost per employee = the
// shortfall below `value` (default 2) of each maximal run of consecutive
// worked days ("if you work, work at least `value` days in a row"); a run
// reaching the last day of the horizon and a pinned-only run are waived. 0 =
// every run is at least `value` days long.
struct MinConsecutiveDaysCost final : DayPresenceConstraint, DescribesRow {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MinConsecutiveDaysCost(double weight = kDefaultWeight, int value = 2)
        : DayPresenceConstraint("minConsecutiveDaysCost", weight, kDefaultLevel), value_(value) {}
    double runCost(std::int32_t len, bool touchesEnd) const override {
        if (touchesEnd) return 0.0;  // C: a run cut by the horizon end may continue past it
        return len < value_ ? static_cast<double>(value_ - len) : 0.0;
    }

    void describe_row(const EmployeeSchedule& /*schedule*/, int /*unit*/, int /*horizon*/,
                      RowRules& rules) const override {
        rules.runs.push_back({"", value_, RowRules::kNoMax, true});
    }

private:
    std::int32_t value_;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_MIN_CONSECUTIVE_DAYS_COST_HPP
