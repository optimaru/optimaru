#ifndef ES_SCORE_CONSTRAINT_TARGET_DAYS_OFF_COST_HPP
#define ES_SCORE_CONSTRAINT_TARGET_DAYS_OFF_COST_HPP

#include "es/score/constraint/common.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// The days off missing to `minCount` among `targetDays` (day indices, for example weekends and
// holidays; a repeated day counts once). A target day after the last shift is off for everyone. The
// default 0 never costs.
struct TargetDaysOffCost final : EsUnitConstraint, DescribesRow {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<TargetDaysOffCost> from(const Params& params) {
        return std::make_unique<TargetDaysOffCost>(kDefaultWeight,
                                                   params.get("target_days", std::vector<int>{}),
                                                   params.get("min_count", 0));
    }

    explicit TargetDaysOffCost(double weight = kDefaultWeight, std::vector<int> targetDays = {},
                               int minCount = 0)
        : EsUnitConstraint("targetDaysOffCost", weight, kDefaultLevel),
          target_(std::move(targetDays)),
          min_(minCount) {
        label = "Target days off[>=" + std::to_string(min_) + "]";  // display only
    }
    void on_reset(const EmployeeSchedule& s) override {
        horizon_ = 0;
        day_.resize(s.shifts.size());
        for (std::size_t i = 0; i < s.shifts.size(); ++i) {
            day_[i] = static_cast<std::int32_t>(s.shifts[i].startDay);
            horizon_ = std::max(horizon_, day_[i] + 1);
        }
        // The table ends where the shifts end: a target day outside it is off and needs no cell.
        isTarget_.assign(horizon_, 0);
        std::vector<int> distinct = target_;
        std::sort(distinct.begin(), distinct.end());
        distinct.erase(std::unique(distinct.begin(), distinct.end()), distinct.end());
        nTarget_ = static_cast<int>(distinct.size());
        for (int d : distinct)
            if (d >= 0 && d < horizon_) isTarget_[d] = 1;
        work_.assign(horizon_, 0);
    }
    double cost(const EmployeeSchedule&, int, const std::vector<int>& members) const override {
        int workedTargets = 0;
        for (int i : members)
            if (isTarget_[day_[i]] && !work_[day_[i]]) {
                work_[day_[i]] = 1;
                ++workedTargets;
            }
        const int off = nTarget_ - workedTargets;
        double c = off < min_ ? static_cast<double>(min_ - off) : 0.0;
        for (int i : members) work_[day_[i]] = 0;
        return c;
    }

    void describe_row(const EmployeeSchedule& /*schedule*/, int /*unit*/, int horizon,
                      RowRules& rules) const override {
        // At least min_ target days off = at most the others worked. When min_ is above their
        // number, cost() adds the difference to every row alike.
        std::vector<char> days(static_cast<std::size_t>(std::max(0, horizon)), 0);
        for (int d : target_)
            if (d >= 0 && d < horizon) days[static_cast<std::size_t>(d)] = 1;
        if (!days.empty())
            rules.totals.push_back(
                    {0, horizon - 1, "", false, 0, std::max(0, nTarget_ - min_), std::move(days)});
    }

private:
    std::vector<int> target_;
    int min_;
    std::vector<std::int32_t> day_;
    std::vector<char> isTarget_;
    mutable std::vector<char> work_;
    int nTarget_ = 0;
    std::int32_t horizon_ = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_TARGET_DAYS_OFF_COST_HPP
