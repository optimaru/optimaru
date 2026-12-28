#ifndef ALB_SCORE_CONSTRAINT_USED_STATIONS_COST_HPP
#define ALB_SCORE_CONSTRAINT_USED_STATIONS_COST_HPP

#include <cstdint>
#include <vector>

#include "alb/score/constraint/common.hpp"

namespace alb {

// The number of stations with at least one task. A global, so that the exponent shapes the count
// itself. Moving one task rarely changes it, hence the solver's CloseStationMove.
struct UsedStationsCost final : MemberChangeGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit UsedStationsCost(double weight = kDefaultWeight)
        : MemberChangeGlobalConstraint("usedStationsCost", weight, kDefaultLevel) {}

    void reset(const AssemblyLineBalancingProblem& problem,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(problem);
        used_ = 0;
        for (const std::vector<int>& members : members_per_unit) used_ += members.empty() ? 0 : 1;
    }

    void on_member_changed(const AssemblyLineBalancingProblem& /*problem*/, int /*unit*/,
                           const std::vector<int>& members, int /*entity*/, bool joined) override {
        // `members` is the station after the change.
        if (joined && members.size() == 1)
            ++used_;
        else if (!joined && members.empty())
            --used_;
    }

    double cost() const override { return static_cast<double>(used_); }

private:
    std::int64_t used_ = 0;
};

}  // namespace alb

#endif  // ALB_SCORE_CONSTRAINT_USED_STATIONS_COST_HPP
