#ifndef MC_SCORE_CONSTRAINT_DIFFERENT_PARTITION_PAIRS_COST_HPP
#define MC_SCORE_CONSTRAINT_DIFFERENT_PARTITION_PAIRS_COST_HPP

#include <vector>

#include "mc/score/constraint/common.hpp"

namespace mc {

// Must-be-apart pairs on one side. Per side: the pairs with both vertices on it. A self-pair always
// costs 1; a repeated pair counts once per entry. The delta counts the vertex's partners on the
// side plus its self-pairs, O(pairs of the vertex).
struct DifferentPartitionPairsCost final : McUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit DifferentPartitionPairsCost(double weight = kDefaultWeight)
        : McUnitConstraint("differentPartitionPairsCost", weight, kDefaultLevel) {}

    void on_reset(const MaxCutProblem& problem) override { detail::requirePrepared(problem); }

    double cost(const MaxCutProblem& problem, int /*unit*/,
                const std::vector<int>& members) const override {
        const std::vector<char> in = detail::memberFlags(problem, members);
        double total = 0.0;
        for (const VertexPair& pair : problem.differentPartitionPairs) {
            if (in[pair.first] && in[pair.second]) total += 1.0;
        }
        return total;
    }

    bool supports_delta() const override { return true; }
    double delta_cost(const MaxCutProblem& problem, int unit, const std::vector<int>& /*members*/,
                      int vertex) const override {
        double delta = problem.diffSelfCount[vertex];
        for (int k = problem.diffStart[vertex]; k < problem.diffStart[vertex + 1]; ++k) {
            if (problem.side[problem.diffPartner[k]] == unit) delta += 1.0;
        }
        return delta;
    }
};

}  // namespace mc

#endif  // MC_SCORE_CONSTRAINT_DIFFERENT_PARTITION_PAIRS_COST_HPP
