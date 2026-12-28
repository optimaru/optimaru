#ifndef CL_SCORE_CONSTRAINT_LOAD_BALANCE_COST_HPP
#define CL_SCORE_CONSTRAINT_LOAD_BALANCE_COST_HPP

#include "cl/score/constraint/common.hpp"

namespace cl {

// How far a load is from being centred. Per container: the distance of its centre of gravity from
// the centre of the floor, in thousandths of the half-diagonal (balancePerMille).
struct LoadBalanceCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LoadBalanceCost(double weight = kDefaultWeight)
        : PackedConstraint("loadBalanceCost", weight, kDefaultLevel) {}

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (members.empty()) return 0.0;
        return static_cast<double>(balancePerMille(problem, unit, packing(problem, unit, members)));
    }
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_LOAD_BALANCE_COST_HPP
