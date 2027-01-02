#ifndef ES_SCORE_CONSTRAINT_SHIFT_COUNT_GAP_COST_HPP
#define ES_SCORE_CONSTRAINT_SHIFT_COUNT_GAP_COST_HPP

#include "es/score/constraint/common.hpp"

namespace es {

// The shifts of the busiest employee minus those of the least busy, beyond `tolerance`, as one
// total over all employees. A histogram of the counts keeps it cheap.
struct ShiftCountGapCost final : EsGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    template <typename Params>
    static std::unique_ptr<ShiftCountGapCost> from(const Params& params) {
        return std::make_unique<ShiftCountGapCost>(kDefaultWeight, params.get("tolerance", 0));
    }

    explicit ShiftCountGapCost(double weight = kDefaultWeight, int tolerance = 0)
        : EsGlobalConstraint("shiftCountGapCost", weight, kDefaultLevel), tolerance_(tolerance) {}
    void reset(const EmployeeSchedule& s,
               const std::vector<std::vector<int>>& members_per_unit) override {
        counts_.assign(members_per_unit.size(), 0);
        hist_.assign(s.shifts.size() + 2, 0);
        for (std::size_t u = 0; u < members_per_unit.size(); ++u) {
            counts_[u] = static_cast<int>(members_per_unit[u].size());
            ++hist_[counts_[u]];
        }
        minC_ = 0;
        maxC_ = static_cast<int>(hist_.size()) - 1;
        tighten();
    }
    void on_unit_changed(const EmployeeSchedule&, int unit,
                         const std::vector<int>& members) override {
        const int oldC = counts_[unit];
        const int newC = static_cast<int>(members.size());
        if (newC == oldC) return;
        --hist_[oldC];
        ++hist_[newC];
        counts_[unit] = newC;
        minC_ = std::min(minC_, newC);
        maxC_ = std::max(maxC_, newC);
        tighten();
    }
    double cost() const override {
        if (counts_.size() < 2) return 0.0;
        const int gap = maxC_ - minC_ - tolerance_;
        return gap > 0 ? static_cast<double>(gap) : 0.0;
    }

private:
    void tighten() {
        while (minC_ < maxC_ && hist_[minC_] == 0) ++minC_;
        while (maxC_ > minC_ && hist_[maxC_] == 0) --maxC_;
    }
    int tolerance_;
    std::vector<int> counts_;  // per employee: assigned shift count
    std::vector<int> hist_;    // count value -> number of employees
    int minC_ = 0, maxC_ = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_SHIFT_COUNT_GAP_COST_HPP
