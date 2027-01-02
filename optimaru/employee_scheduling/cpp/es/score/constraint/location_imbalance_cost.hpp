#ifndef ES_SCORE_CONSTRAINT_LOCATION_IMBALANCE_COST_HPP
#define ES_SCORE_CONSTRAINT_LOCATION_IMBALANCE_COST_HPP

#include "es/score/constraint/common.hpp"
#include "optimaru/score/constraint/fairness.hpp"

namespace es {

// How unevenly a count is spread over the employees with `workerSkill` (empty = all), as one total.
// The count is their shifts at `location` (empty = all work), or their days off among
// `offTargetDays` when that is not empty. `metric` "ssd" is the square root of the summed squared
// deviations, rounded as in ShiftCountImbalanceCost; "gap" is max - min beyond `tolerance`. 0 with
// fewer than two employees.
struct LocationImbalanceCost final : EsGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<LocationImbalanceCost> from(const Params& params) {
        return std::make_unique<LocationImbalanceCost>(
                kDefaultWeight, params.get("location", std::string()),
                params.get("worker_skill", std::string()), params.get("metric", std::string("ssd")),
                params.get("tolerance", 0), params.get("off_target_days", std::vector<int>{}));
    }

    explicit LocationImbalanceCost(double weight = kDefaultWeight, std::string location = {},
                                   std::string workerSkill = {}, std::string metric = "ssd",
                                   int tolerance = 0, std::vector<int> offTargetDays = {})
        : EsGlobalConstraint("locationImbalanceCost", weight, kDefaultLevel),
          loc_(std::move(location)),
          skill_(std::move(workerSkill)),
          metric_(std::move(metric)),
          tolerance_(tolerance),
          target_(std::move(offTargetDays)) {
        label = "Balance[" +
                (!target_.empty() ? std::string("off-target")
                                  : (loc_.empty() ? std::string("work") : loc_)) +
                " " + (skill_.empty() ? std::string("all") : skill_) + " " + metric_ +
                "]";  // display only
    }
    void reset(const EmployeeSchedule& s,
               const std::vector<std::vector<int>>& members_per_unit) override {
        match_.resize(s.shifts.size());
        day_.resize(s.shifts.size());
        horizon_ = 0;
        for (std::size_t i = 0; i < s.shifts.size(); ++i) {
            match_[i] = (loc_.empty() || s.shifts[i].location == loc_) ? 1 : 0;
            day_[i] = static_cast<std::int32_t>(s.shifts[i].startDay);
            horizon_ = std::max(horizon_, day_[i] + 1);
        }
        useOff_ = !target_.empty();
        isTarget_.assign(horizon_, 0);
        nTarget_ = 0;
        if (useOff_)
            for (int d : target_)
                if (d >= 0 && d < horizon_ && !isTarget_[d]) {
                    isTarget_[d] = 1;
                    ++nTarget_;
                }
        applies_.assign(members_per_unit.size(), skill_.empty() ? 1 : 0);
        if (!skill_.empty())
            for (std::size_t e = 0; e < s.employees.size(); ++e)
                applies_[e] = s.employees[e].skills.count(skill_) ? 1 : 0;
        seen_.assign(horizon_, 0);
        counts_.assign(members_per_unit.size(), 0);
        sum_ = 0;
        sumSq_ = 0;
        applicableCount_ = 0;
        histogram_.assign(std::max(s.shifts.size(), static_cast<std::size_t>(horizon_)) + 2, 0);
        minCount_ = static_cast<int>(histogram_.size()) - 1;
        maxCount_ = 0;
        gapMetric_ = metric_ == "gap";
        for (std::size_t u = 0; u < members_per_unit.size(); ++u) {
            counts_[u] = computeCount(members_per_unit[u]);
            if (!applies_[u]) continue;
            const long count = counts_[u];
            sum_ += count;
            sumSq_ += count * count;
            ++applicableCount_;
            ++histogram_[count];
            minCount_ = std::min(minCount_, static_cast<int>(count));
            maxCount_ = std::max(maxCount_, static_cast<int>(count));
        }
        tightenHistogram();
    }
    void on_unit_changed(const EmployeeSchedule&, int unit,
                         const std::vector<int>& members) override {
        if (!applies_[unit]) return;
        updateCount(unit, computeCount(members));
    }
    double cost() const override {
        if (applicableCount_ < 2) return 0.0;
        if (gapMetric_) {
            const long gap = maxCount_ - minCount_ - tolerance_;
            return gap > 0 ? static_cast<double>(gap) : 0.0;
        }
        return optimaru::unfairness_from_aggregates(sum_, sumSq_, applicableCount_);
    }

private:
    void updateCount(int unit, long newCount) {
        const long oldCount = counts_[unit];
        if (newCount == oldCount) return;
        counts_[unit] = newCount;
        sum_ += newCount - oldCount;
        sumSq_ += newCount * newCount - oldCount * oldCount;
        --histogram_[oldCount];
        ++histogram_[newCount];
        minCount_ = std::min(minCount_, static_cast<int>(newCount));
        maxCount_ = std::max(maxCount_, static_cast<int>(newCount));
        tightenHistogram();
    }
    void tightenHistogram() {
        if (applicableCount_ == 0) {
            minCount_ = maxCount_ = 0;
            return;
        }
        while (minCount_ < maxCount_ && histogram_[minCount_] == 0) ++minCount_;
        while (maxCount_ > minCount_ && histogram_[maxCount_] == 0) --maxCount_;
    }
    long computeCount(const std::vector<int>& members) const {
        if (useOff_) {
            long worked = 0;
            for (int i : members)
                if (isTarget_[day_[i]] && !seen_[day_[i]]) {
                    seen_[day_[i]] = 1;
                    ++worked;
                }
            for (int i : members) seen_[day_[i]] = 0;
            return nTarget_ - worked;  // off days among the target set
        }
        long c = 0;
        for (int i : members) c += match_[i];
        return c;
    }
    std::string loc_, skill_, metric_;
    int tolerance_;
    std::vector<int> target_;
    bool useOff_ = false;
    std::vector<char> match_, applies_, isTarget_;
    std::vector<std::int32_t> day_;
    mutable std::vector<char> seen_;
    std::vector<long> counts_;
    int nTarget_ = 0;
    std::int32_t horizon_ = 0;
    long sum_ = 0;
    long sumSq_ = 0;
    int applicableCount_ = 0;
    std::vector<int> histogram_;
    int minCount_ = 0;
    int maxCount_ = 0;
    bool gapMetric_ = false;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_LOCATION_IMBALANCE_COST_HPP
