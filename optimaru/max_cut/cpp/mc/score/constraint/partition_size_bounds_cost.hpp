#ifndef MC_SCORE_CONSTRAINT_PARTITION_SIZE_BOUNDS_COST_HPP
#define MC_SCORE_CONSTRAINT_PARTITION_SIZE_BOUNDS_COST_HPP

#include <algorithm>
#include <vector>

#include "mc/score/constraint/common.hpp"

namespace mc {

// Hard, weight 1: partitionSizeBoundsCost — the vertices a side has fewer
// than min_partition_size or more than max_partition_size. Raw cost per side
// u = max(0, min - n_u) + max(0, n_u - max) with n_u the side's size (min
// defaults to 0, max to |V|), so 0 = both sides within the bounds. The clamp is not
// additive per member, but its delta is exact all the same: the side's size with and
// without the vertex, both read off members.size() (the vertex is a member right
// after a join and no longer one after a leave; problem.side says which).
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
