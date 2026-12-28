#ifndef CL_SCORE_CONSTRAINT_USED_LENGTH_COST_HPP
#define CL_SCORE_CONSTRAINT_USED_LENGTH_COST_HPP

#include "cl/score/constraint/common.hpp"

namespace cl {

// How far the load reaches from the closed end. Per container: the largest x + length of its placed
// items, in the caller's length unit.
struct UsedLengthCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit UsedLengthCost(double weight = kDefaultWeight)
        : PackedConstraint("usedLengthCost", weight, kDefaultLevel) {}

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (members.empty()) return 0.0;
        return static_cast<double>(packing(problem, unit, members).usedLength);
    }
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_USED_LENGTH_COST_HPP
