#ifndef ES_SCORE_CONSTRAINT_WORKER_LOCATION_COUNT_COST_HPP
#define ES_SCORE_CONSTRAINT_WORKER_LOCATION_COUNT_COST_HPP

#include "es/score/constraint/common.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// For an employee with `workerSkill` (empty = all), the number of shifts at `location` (empty =
// any) over the whole schedule: what is missing to `minCount` or beyond `maxCount` (< 0 = no cap).
// Pinned shifts are left out. The defaults never cost.
struct WorkerLocationCountCost final : EsUnitConstraint, DescribesRow {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<WorkerLocationCountCost> from(const Params& params) {
        return std::make_unique<WorkerLocationCountCost>(
                kDefaultWeight, params.get("location", std::string()),
                params.get("worker_skill", std::string()), params.get("min_count", 0),
                params.get("max_count", -1));
    }

    explicit WorkerLocationCountCost(double weight = kDefaultWeight, std::string location = {},
                                     std::string workerSkill = {}, int minCount = 0,
                                     int maxCount = -1)
        : EsUnitConstraint("workerLocationCountCost", weight, kDefaultLevel),
          loc_(std::move(location)),
          skill_(std::move(workerSkill)),
          min_(minCount),
          max_(maxCount) {
        label = "Worker location count[" + (loc_.empty() ? std::string("work") : loc_) + " " +
                (skill_.empty() ? std::string("all") : skill_) + " " + std::to_string(min_) + ".." +
                (max_ < 0 ? std::string("inf") : std::to_string(max_)) + "]";  // display only
    }
    void on_reset(const EmployeeSchedule& s) override {
        match_.resize(s.shifts.size());
        for (std::size_t i = 0; i < s.shifts.size(); ++i)
            match_[i] = (loc_.empty() || s.shifts[i].location == loc_) ? 1 : 0;
        applies_.assign(s.employees.size(), skill_.empty() ? 1 : 0);
        if (!skill_.empty())
            for (std::size_t e = 0; e < s.employees.size(); ++e)
                applies_[e] = s.employees[e].skills.count(skill_) ? 1 : 0;
    }
    double cost(const EmployeeSchedule& s, int unit,
                const std::vector<int>& members) const override {
        if (!applies_[unit]) return 0.0;
        int cnt = 0;
        for (int i : members)
            if (!s.shifts[i].pinned) cnt += match_[i];  // the horizon count excludes pinned history
        double c = 0;
        if (cnt < min_) c += min_ - cnt;
        if (max_ >= 0 && cnt > max_) c += cnt - max_;
        return c;
    }

    void describe_row(const EmployeeSchedule& s, int unit, int horizon,
                      RowRules& rules) const override {
        if (!skill_.empty() &&
            s.employees[static_cast<std::size_t>(unit)].skills.count(skill_) == 0)
            return;
        // cost() leaves pinned shifts out but a total counts them, so its bounds go up by them.
        std::int64_t pinned = 0;
        for (const Shift& shift : s.shifts)
            pinned += shift.pinned && shift.employeeIndex == unit &&
                      (loc_.empty() || shift.location == loc_);
        rules.totals.push_back({0,
                                horizon - 1,
                                loc_,
                                false,
                                min_ > 0 ? min_ + pinned : 0,
                                max_ < 0 ? RowRules::kNoMax : max_ + pinned,
                                {}});
    }

private:
    std::string loc_, skill_;
    int min_, max_;
    std::vector<char> match_, applies_;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_WORKER_LOCATION_COUNT_COST_HPP
