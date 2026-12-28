#ifndef MC_SCORE_CONSTRAINT_PARTITION_SIZE_BOUNDS_COST_HPP
#define MC_SCORE_CONSTRAINT_PARTITION_SIZE_BOUNDS_COST_HPP

#include <algorithm>
#include <vector>

#include "mc/score/constraint/common.hpp"

namespace mc {

// Vertices below the minimum or above the maximum size of a side. Per side: max(0, min - n) +
// max(0, n - max). The delta compares the side with and without the vertex, which is a member right
// after a join and none after a leave; problem.side says which.
struct PartitionSizeBoundsCost final : McUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit PartitionSizeBoundsCost(double weight = kDefaultWeight)
        : McUnitConstraint("partitionSizeBoundsCost", weight, kDefaultLevel) {}

    void on_reset(const MaxCutProblem& problem) override { detail::requirePrepared(problem); }

    double cost(const MaxCutProblem& problem, int /*unit*/,
                const std::vector<int>& members) const override {
        return static_cast<double>(outside(problem, static_cast<int>(members.size())));
    }

    bool supports_delta() const override { return true; }
    double delta_cost(const MaxCutProblem& problem, int unit, const std::vector<int>& members,
                      int vertex) const override {
        const int with = static_cast<int>(members.size()) + (problem.side[vertex] == unit ? 0 : 1);
        return static_cast<double>(outside(problem, with) - outside(problem, with - 1));
    }

private:
    static int outside(const MaxCutProblem& problem, int n) {
        return std::max(0, problem.minSize() - n) + std::max(0, n - problem.max_size());
    }
};

}  // namespace mc

#endif  // MC_SCORE_CONSTRAINT_PARTITION_SIZE_BOUNDS_COST_HPP
