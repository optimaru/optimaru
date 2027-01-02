#ifndef ES_SCORE_CONSTRAINT_WEEKLY_MINUTES_GAP_COST_HPP
#define ES_SCORE_CONSTRAINT_WEEKLY_MINUTES_GAP_COST_HPP

#include "es/score/constraint/common.hpp"

namespace es {

// Per week (7-day blocks from day 0), the minutes of the busiest employee minus those of the least
// busy, beyond `toleranceMinutes` (default 120), summed and divided by 60: hours, to be comparable
// to the other soft costs. Everyone is compared, also those without work. A change updates one
// employee's row; cost() goes over employees x weeks.
struct WeeklyMinutesGapCost final : EsGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<WeeklyMinutesGapCost> from(const Params& params) {
        return std::make_unique<WeeklyMinutesGapCost>(kDefaultWeight,
                                                      params.get("tolerance_minutes", 120));
    }

    explicit WeeklyMinutesGapCost(double weight = kDefaultWeight, int toleranceMinutes = 120)
        : EsGlobalConstraint("weeklyMinutesGapCost", weight, kDefaultLevel),
          tolerance_(toleranceMinutes) {}
    void reset(const EmployeeSchedule& s,
               const std::vector<std::vector<int>>& members_per_unit) override {
        units_ = static_cast<int>(members_per_unit.size());
        weeks_ = 0;
        shiftWeek_.resize(s.shifts.size());
        shiftDur_.resize(s.shifts.size());
        for (std::size_t i = 0; i < s.shifts.size(); ++i) {
            shiftWeek_[i] = static_cast<int>(s.shifts[i].startDay / 7);
            shiftDur_[i] = static_cast<std::int64_t>(s.shifts[i].end - s.shifts[i].start);
            weeks_ = std::max(weeks_, shiftWeek_[i] + 1);
        }
        weekMinutes_.assign(static_cast<std::size_t>(units_) * weeks_, 0);
        for (int u = 0; u < units_; ++u) recomputeUnit(u, members_per_unit[u]);
    }
    void on_unit_changed(const EmployeeSchedule&, int unit,
                         const std::vector<int>& members) override {
        recomputeUnit(unit, members);
    }
    double cost() const override {
        if (units_ < 2 || weeks_ == 0) return 0.0;
        double c = 0;
        for (int w = 0; w < weeks_; ++w) {
            std::int64_t mn = weekMinutes_[w], mx = weekMinutes_[w];  // unit 0
            for (int u = 1; u < units_; ++u) {
                const std::int64_t v = weekMinutes_[static_cast<std::size_t>(u) * weeks_ + w];
                if (v < mn) mn = v;
                if (v > mx) mx = v;
            }
            const std::int64_t gap = mx - mn - tolerance_;
            if (gap > 0) c += static_cast<double>(gap) / 60.0;  // minutes -> hours
        }
        return c;
    }

private:
    void recomputeUnit(int unit, const std::vector<int>& members) {
        std::int64_t* row = weekMinutes_.data() + static_cast<std::size_t>(unit) * weeks_;
        for (int w = 0; w < weeks_; ++w) row[w] = 0;
        for (int i : members) row[shiftWeek_[i]] += shiftDur_[i];
    }
    int tolerance_;
    int units_ = 0, weeks_ = 0;
    std::vector<int> shiftWeek_;             // shift -> week
    std::vector<std::int64_t> shiftDur_;     // shift -> duration minutes
    std::vector<std::int64_t> weekMinutes_;  // unit*weeks + week -> minutes
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_WEEKLY_MINUTES_GAP_COST_HPP
