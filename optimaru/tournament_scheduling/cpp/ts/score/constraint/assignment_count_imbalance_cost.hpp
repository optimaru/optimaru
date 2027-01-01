#ifndef TS_SCORE_CONSTRAINT_ASSIGNMENT_COUNT_IMBALANCE_COST_HPP
#define TS_SCORE_CONSTRAINT_ASSIGNMENT_COUNT_IMBALANCE_COST_HPP

#include "ts/score/constraint/common.hpp"
#include "optimaru/score/constraint/fairness.hpp"

namespace ts {

// How unevenly the assignments are spread over the teams. One total: the unfairness of the
// assignments per team, sqrt(sum(load^2) - sum(load)^2 / n), rounded to 6 significant digits. Teams
// without an assignment are left out, so n is the number of loaded teams.
//
// Global, because it is no sum over the teams. Its three aggregates change in O(1) per join or
// leave and undo exactly.
struct AssignmentCountImbalanceCost final : MemberChangeGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit AssignmentCountImbalanceCost(double weight = kDefaultWeight)
        : MemberChangeGlobalConstraint("assignmentCountImbalanceCost", weight, kDefaultLevel) {}
    void reset(const TournamentSchedule& /*schedule*/,
               const std::vector<std::vector<int>>& members_per_unit) override {
        loads_.assign(members_per_unit.size(), 0);
        sum_ = 0;
        sumSquares_ = 0;
        loaded_ = 0;
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            const std::int64_t load = static_cast<std::int64_t>(members_per_unit[unit].size());
            loads_[unit] = load;
            if (load == 0) continue;
            sum_ += load;
            sumSquares_ += load * load;
            ++loaded_;
        }
    }
    void on_member_changed(const TournamentSchedule& /*schedule*/, int unit,
                           const std::vector<int>& /*members*/, int /*entity*/,
                           bool joined) override {
        std::int64_t& load = loads_[unit];
        if (joined) {
            if (load == 0) ++loaded_;
            sum_ += 1;
            sumSquares_ += 2 * load + 1;
            ++load;
            return;
        }
        sum_ -= 1;
        sumSquares_ += (load - 1) * (load - 1) - load * load;
        --load;
        if (load == 0) --loaded_;
    }
    double cost() const override {
        return optimaru::unfairness_from_aggregates(sum_, sumSquares_, loaded_);
    }

private:
    std::vector<std::int64_t> loads_;  // per unit: assignment count
    std::int64_t sum_ = 0;
    std::int64_t sumSquares_ = 0;
    int loaded_ = 0;  // teams with load >= 1 (the unfairness item count)
};

}  // namespace ts

#endif  // TS_SCORE_CONSTRAINT_ASSIGNMENT_COUNT_IMBALANCE_COST_HPP
