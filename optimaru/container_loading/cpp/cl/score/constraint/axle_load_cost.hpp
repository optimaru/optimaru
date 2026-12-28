#ifndef CL_SCORE_CONSTRAINT_AXLE_LOAD_COST_HPP
#define CL_SCORE_CONSTRAINT_AXLE_LOAD_COST_HPP

#include <cstddef>
#include <vector>

#include "cl/score/constraint/common.hpp"

namespace cl {

// Axle groups loaded above their limit. Per container with two axle groups: the largest excess of
// any stage of the route (axleExcess). Evaluates only the containers with axle groups.
struct AxleLoadCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit AxleLoadCost(double weight = kDefaultWeight)
        : PackedConstraint("axleLoadCost", weight, kDefaultLevel) {}

    void on_reset(const ContainerLoadingProblem& problem) override {
        PackedConstraint::on_reset(problem);
        scoped_.clear();
        for (std::size_t c = 0; c < problem.containers.size(); ++c) {
            if (!problem.containers[c].axleGroups.empty()) scoped_.push_back(static_cast<int>(c));
        }
    }
    const std::vector<int>* scoped_units() const override { return &scoped_; }

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (problem.containers[static_cast<std::size_t>(unit)].axleGroups.empty() ||
            members.empty())
            return 0.0;
        return static_cast<double>(axleExcess(problem, unit, packing(problem, unit, members)));
    }

private:
    std::vector<int> scoped_;
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_AXLE_LOAD_COST_HPP
