#ifndef ES_SCORE_CONSTRAINT_MAX_CONSECUTIVE_DAYS_COST_HPP
#define ES_SCORE_CONSTRAINT_MAX_CONSECUTIVE_DAYS_COST_HPP

#include "es/score/constraint/day_presence_constraint.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// The days beyond `value` in every run of consecutive worked days (value 6: a run of 8 costs 2). A
// run of pinned days only is skipped.
struct MaxConsecutiveDaysCost final : DayPresenceConstraint, DescribesRow {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<MaxConsecutiveDaysCost> from(const Params& params) {
        return std::make_unique<MaxConsecutiveDaysCost>(kDefaultWeight, params.get("value", 6));
    }

    explicit MaxConsecutiveDaysCost(double weight = kDefaultWeight, int value = 6)
        : DayPresenceConstraint("maxConsecutiveDaysCost", weight, kDefaultLevel), value_(value) {}
    double runCost(std::int32_t len, bool /*touchesEnd*/) const override {
        return len > value_ ? static_cast<double>(len - value_) : 0.0;  // excess always counts
    }

    void describe_row(const EmployeeSchedule& /*schedule*/, int /*unit*/, int /*horizon*/,
                      RowRules& rules) const override {
        rules.runs.push_back({"", 0, value_, true});
    }

private:
    std::int32_t value_;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_MAX_CONSECUTIVE_DAYS_COST_HPP
