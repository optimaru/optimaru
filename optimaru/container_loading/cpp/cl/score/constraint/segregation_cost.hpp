#ifndef CL_SCORE_CONSTRAINT_SEGREGATION_COST_HPP
#define CL_SCORE_CONSTRAINT_SEGREGATION_COST_HPP

#include <cstddef>
#include <vector>

#include "cl/score/constraint/common.hpp"

namespace cl {

// Items a segregation rule keeps apart and the load does not. Per container: the pairs that break a
// rule (segregationPairs). Evaluates nothing when no rule names an item's class.
struct SegregationCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit SegregationCost(double weight = kDefaultWeight)
        : PackedConstraint("segregationCost", weight, kDefaultLevel) {}

    void on_reset(const ContainerLoadingProblem& problem) override {
        PackedConstraint::on_reset(problem);
        scoped_.clear();
        if (problem.anySegregation) {
            for (std::size_t c = 0; c < problem.containers.size(); ++c)
                scoped_.push_back(static_cast<int>(c));
        }
    }
    const std::vector<int>* scoped_units() const override { return &scoped_; }

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (!problem.anySegregation || members.empty()) return 0.0;
        return static_cast<double>(segregationPairs(problem, packing(problem, unit, members)));
    }

private:
    std::vector<int> scoped_;
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_SEGREGATION_COST_HPP
