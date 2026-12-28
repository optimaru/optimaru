#ifndef MC_SCORE_CONSTRAINT_FIXED_PARTITION_COST_HPP
#define MC_SCORE_CONSTRAINT_FIXED_PARTITION_COST_HPP

#include <vector>

#include "mc/score/constraint/common.hpp"

namespace mc {

// Fixed vertices on the wrong side. Per side: its members with another fixedSide. The search never
// moves a fixed vertex, so only a warm start that contradicts fixedSide makes this positive.
struct FixedPartitionCost final : McUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit FixedPartitionCost(double weight = kDefaultWeight)
        : McUnitConstraint("fixedPartitionCost", weight, kDefaultLevel) {}

    void on_reset(const MaxCutProblem& problem) override { detail::requirePrepared(problem); }

    double cost(const MaxCutProblem& problem, int unit,
                const std::vector<int>& members) const override {
        double total = 0.0;
        for (int v : members) total += offSide(problem, unit, v);
        return total;
    }

    bool supports_delta() const override { return true; }
    double delta_cost(const MaxCutProblem& problem, int unit, const std::vector<int>& /*members*/,
                      int vertex) const override {
        return offSide(problem, unit, vertex);
    }

private:
    static double offSide(const MaxCutProblem& problem, int unit, int vertex) {
        const int fixed = problem.fixedSide[vertex];
        return fixed >= 0 && fixed != unit ? 1.0 : 0.0;
    }
};

}  // namespace mc

#endif  // MC_SCORE_CONSTRAINT_FIXED_PARTITION_COST_HPP
