#ifndef MC_SCORE_CONSTRAINT_SAME_PARTITION_PAIRS_COST_HPP
#define MC_SCORE_CONSTRAINT_SAME_PARTITION_PAIRS_COST_HPP

#include <vector>

#include "mc/score/constraint/common.hpp"

namespace mc {

// Must-be-together pairs that are split. Per side: the pairs with the first vertex on it and the
// second not, so a split pair counts once. A self-pair costs nothing; a repeated pair counts once
// per entry. O(pairs of the vertex) per delta: with v first it adds the pairs whose partner is
// elsewhere, with v second it removes those whose partner is here.
struct SamePartitionPairsCost final : McUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit SamePartitionPairsCost(double weight = kDefaultWeight)
        : McUnitConstraint("samePartitionPairsCost", weight, kDefaultLevel) {}

    void on_reset(const MaxCutProblem& problem) override { detail::requirePrepared(problem); }

    double cost(const MaxCutProblem& problem, int /*unit*/,
                const std::vector<int>& members) const override {
        const std::vector<char> in = detail::memberFlags(problem, members);
        double total = 0.0;
        for (const VertexPair& pair : problem.samePartitionPairs) {
            if (in[pair.first] && !in[pair.second]) total += 1.0;
        }
        return total;
    }

    bool supports_delta() const override { return true; }
    double delta_cost(const MaxCutProblem& problem, int unit, const std::vector<int>& /*members*/,
                      int vertex) const override {
        double delta = 0.0;
        for (int k = problem.sameAsFirstStart[vertex]; k < problem.sameAsFirstStart[vertex + 1];
             ++k) {
            if (problem.side[problem.sameAsFirstPartner[k]] != unit) delta += 1.0;
        }
        for (int k = problem.sameAsSecondStart[vertex]; k < problem.sameAsSecondStart[vertex + 1];
             ++k) {
            if (problem.side[problem.sameAsSecondPartner[k]] == unit) delta -= 1.0;
        }
        return delta;
    }
};

}  // namespace mc

#endif  // MC_SCORE_CONSTRAINT_SAME_PARTITION_PAIRS_COST_HPP
