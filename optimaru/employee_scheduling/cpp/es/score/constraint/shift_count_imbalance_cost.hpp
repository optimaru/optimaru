#ifndef ES_SCORE_CONSTRAINT_SHIFT_COUNT_IMBALANCE_COST_HPP
#define ES_SCORE_CONSTRAINT_SHIFT_COUNT_IMBALANCE_COST_HPP

#include "es/score/constraint/common.hpp"
#include "optimaru/score/constraint/fairness.hpp"

namespace es {

// How unevenly the shifts are spread: sqrt(sum of squared deviations from the mean count), rounded
// to 6 significant figures, as one total over all employees. Kept up to date through the sum and
// the sum of squares.
struct ShiftCountImbalanceCost final : EsGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit ShiftCountImbalanceCost(double weight = kDefaultWeight)
        : EsGlobalConstraint("shiftCountImbalanceCost", weight, kDefaultLevel) {}

    void reset(const EmployeeSchedule& /*s*/,
               const std::vector<std::vector<int>>& members_per_unit) override {
        n_ = static_cast<int>(members_per_unit.size());
        counts_.assign(n_, 0);
        sum_ = 0;
        sumSq_ = 0;
        for (int u = 0; u < n_; ++u) {
            long c = static_cast<long>(members_per_unit[u].size());
            counts_[u] = c;
            sum_ += c;
            sumSq_ += c * c;
        }
    }
    void on_unit_changed(const EmployeeSchedule& /*s*/, int unit,
                         const std::vector<int>& members) override {
        long oldCount = counts_[unit];
        long newCount = static_cast<long>(members.size());
        sum_ += newCount - oldCount;
        sumSq_ += newCount * newCount - oldCount * oldCount;
        counts_[unit] = newCount;
    }
    bool supports_member_change() const override { return true; }
    void on_member_changed(const EmployeeSchedule& s, int unit, const std::vector<int>& members,
                           int, bool) override {
        on_unit_changed(s, unit, members);
    }
    double cost() const override { return optimaru::unfairness_from_aggregates(sum_, sumSq_, n_); }

private:
    std::vector<long> counts_;
    long sum_ = 0;
    long sumSq_ = 0;
    int n_ = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_SHIFT_COUNT_IMBALANCE_COST_HPP
