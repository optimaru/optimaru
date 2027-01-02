#ifndef ES_SCORE_CONSTRAINT_REST_AFTER_CONSECUTIVE_WORK_COST_HPP
#define ES_SCORE_CONSTRAINT_REST_AFTER_CONSECUTIVE_WORK_COST_HPP

#include "es/score/constraint/common.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// After a run of `workDays` or more worked days, the days off missing to `restDays` before the next
// work: restDays - gap per run. A run at the end of the schedule costs nothing. The defaults (6, 3)
// with MaxConsecutiveDaysCost(6) give six days on, three off. A gap is at least 1 day, so restDays
// 1 never costs.
struct RestAfterConsecutiveWorkCost final : EsUnitConstraint, DescribesRow {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<RestAfterConsecutiveWorkCost> from(const Params& params) {
        return std::make_unique<RestAfterConsecutiveWorkCost>(
                kDefaultWeight, params.get("work_days", 6), params.get("rest_days", 3));
    }

    explicit RestAfterConsecutiveWorkCost(double weight = kDefaultWeight, int workDays = 6,
                                          int restDays = 3)
        : EsUnitConstraint("restAfterConsecutiveWorkCost", weight, kDefaultLevel),
          workDays_(workDays),
          restDays_(restDays) {}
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
        double c = 0;
        std::int32_t run = 0;       // current run of consecutive worked days
        std::int32_t gap = 0;       // current run of consecutive rest days
        std::int32_t priorRun = 0;  // worked-run preceding the current gap
        for (std::int32_t d = 0; d < horizon_; ++d) {
            if (worked_[d]) {
                if (gap > 0) {  // a rest gap ends because work resumes here
                    if (priorRun >= workDays_ && gap < restDays_) c += restDays_ - gap;
                    gap = 0;
                    priorRun = 0;
                }
                ++run;
            } else {
                if (run > 0) {
                    priorRun = run;
                    run = 0;
                }
                ++gap;
            }
        }
        for (int i : members) worked_[day_[i]] = 0;  // restore the scratch
        return c;
    }

    void describe_row(const EmployeeSchedule& /*schedule*/, int /*unit*/, int /*horizon*/,
                      RowRules& rules) const override {
        rules.rests.push_back({workDays_, restDays_});
    }

private:
    std::int32_t workDays_, restDays_;
    std::vector<std::int32_t> day_;     // shift -> start day
    mutable std::vector<char> worked_;  // scratch, zeroed after use
    std::int32_t horizon_ = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_REST_AFTER_CONSECUTIVE_WORK_COST_HPP
