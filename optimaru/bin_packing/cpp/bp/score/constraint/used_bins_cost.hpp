#ifndef BP_SCORE_CONSTRAINT_USED_BINS_COST_HPP
#define BP_SCORE_CONSTRAINT_USED_BINS_COST_HPP

#include "bp/score/constraint/common.hpp"

namespace bp {

// The number of bins with at least one item. A global, so that the exponent shapes the count
// itself. O(1) per change. Moving one item rarely changes it, hence EmptyBinMove and RepackMove.
struct UsedBinsCost final : BpGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit UsedBinsCost(double weight = kDefaultWeight)
        : BpGlobalConstraint("usedBinsCost", weight, kDefaultLevel) {}
    void reset(const BinPackingProblem& problem,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(problem);
        used_.assign(members_per_unit.size(), 0);
        count_ = 0;
        for (std::size_t bin = 0; bin < members_per_unit.size(); ++bin) {
            if (!members_per_unit[bin].empty()) {
                used_[bin] = 1;
                ++count_;
            }
        }
    }
    void on_unit_changed(const BinPackingProblem& /*problem*/, int unit,
                         const std::vector<int>& members) override {
        const char now = members.empty() ? 0 : 1;
        count_ += now - used_[unit];
        used_[unit] = now;
    }
    bool supports_member_change() const override { return true; }
    void on_member_changed(const BinPackingProblem& problem, int unit,
                           const std::vector<int>& members, int /*entity*/,
                           bool /*joined*/) override {
        on_unit_changed(problem, unit, members);  // `members` is after the change
    }
    double cost() const override { return static_cast<double>(count_); }

private:
    std::vector<char> used_;  // per bin: holds at least one item
    int count_ = 0;
};

}  // namespace bp

#endif  // BP_SCORE_CONSTRAINT_USED_BINS_COST_HPP
