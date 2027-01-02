#ifndef ES_SCORE_CONSTRAINT_MIN_CONSECUTIVE_DAYS_COST_HPP
#define ES_SCORE_CONSTRAINT_MIN_CONSECUTIVE_DAYS_COST_HPP

#include "es/score/constraint/day_presence_constraint.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// The days missing to `value` in every run of consecutive worked days. A run that reaches the last
// day, or has only pinned days, costs nothing.
struct MinConsecutiveDaysCost final : DayPresenceConstraint, DescribesRow {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<MinConsecutiveDaysCost> from(const Params& params) {
        return std::make_unique<MinConsecutiveDaysCost>(kDefaultWeight, params.get("value", 2));
    }

    explicit MinConsecutiveDaysCost(double weight = kDefaultWeight, int value = 2)
        : DayPresenceConstraint("minConsecutiveDaysCost", weight, kDefaultLevel), value_(value) {}
    double runCost(std::int32_t len, bool touchesEnd) const override {
        if (touchesEnd) return 0.0;  // it may continue after the schedule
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
