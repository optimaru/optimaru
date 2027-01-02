#ifndef ES_SCORE_CONSTRAINT_MAX_CONSECUTIVE_DAYS_OFF_COST_HPP
#define ES_SCORE_CONSTRAINT_MAX_CONSECUTIVE_DAYS_OFF_COST_HPP

#include "es/score/constraint/common.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// The days beyond `value` in every run of days off between two worked days. Days off at the start
// and end of the schedule are not counted. No delta_cost: a changed employee is costed again.
struct MaxConsecutiveDaysOffCost final : EsUnitConstraint, DescribesRow {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<MaxConsecutiveDaysOffCost> from(const Params& params) {
        return std::make_unique<MaxConsecutiveDaysOffCost>(kDefaultWeight, params.get("value", 3));
    }

    explicit MaxConsecutiveDaysOffCost(double weight = kDefaultWeight, int value = 3)
        : EsUnitConstraint("maxConsecutiveDaysOffCost", weight, kDefaultLevel), value_(value) {}
    void on_reset(const EmployeeSchedule& s) override {
        horizon_ = 0;
        day_.resize(s.shifts.size());
        for (std::size_t i = 0; i < s.shifts.size(); ++i) {
            day_[i] = static_cast<std::int32_t>(s.shifts[i].startDay);
            horizon_ = std::max(horizon_, day_[i] + 1);
        }
        worked_.assign(horizon_, 0);
    }
    double cost(const EmployeeSchedule&, int /*unit*/,
                const std::vector<int>& members) const override {
        for (int i : members) worked_[day_[i]] = 1;
        std::int32_t first = -1, last = -1;
        for (std::int32_t d = 0; d < horizon_; ++d)
            if (worked_[d]) {
                if (first < 0) first = d;
                last = d;
            }
        double c = 0;
        std::int32_t run = 0;  // consecutive off days between first..last (interior)
        for (std::int32_t d = first; d >= 0 && d <= last; ++d) {
            if (worked_[d]) {
                if (run > value_) c += run - value_;
                run = 0;
            } else {
                ++run;
            }
        }
        for (int i : members) worked_[day_[i]] = 0;  // restore the scratch
        return c;
    }

    void describe_row(const EmployeeSchedule& /*schedule*/, int /*unit*/, int /*horizon*/,
                      RowRules& rules) const override {
        rules.gaps.push_back({0, value_});
    }

private:
    std::int32_t value_;
    std::vector<std::int32_t> day_;     // shift -> start day
    mutable std::vector<char> worked_;  // scratch, zeroed after use
    std::int32_t horizon_ = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_MAX_CONSECUTIVE_DAYS_OFF_COST_HPP
