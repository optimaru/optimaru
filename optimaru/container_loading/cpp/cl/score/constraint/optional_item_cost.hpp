#ifndef CL_SCORE_CONSTRAINT_OPTIONAL_ITEM_COST_HPP
#define CL_SCORE_CONSTRAINT_OPTIONAL_ITEM_COST_HPP

#include <cstddef>
#include <vector>

#include "cl/score/constraint/common.hpp"

namespace cl {

// Optional items left out. Per container: the priorities of its unplaced optional items. Evaluates
// nothing when no item is optional.
struct OptionalItemCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit OptionalItemCost(double weight = kDefaultWeight)
        : PackedConstraint("optionalItemCost", weight, kDefaultLevel) {}

    void on_reset(const ContainerLoadingProblem& problem) override {
        PackedConstraint::on_reset(problem);
        scoped_.clear();
        if (problem.anyOptional) {
            for (std::size_t c = 0; c < problem.containers.size(); ++c)
                scoped_.push_back(static_cast<int>(c));
        }
    }
    const std::vector<int>* scoped_units() const override { return &scoped_; }

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (!problem.anyOptional || members.empty()) return 0.0;
        return static_cast<double>(optionalCost(problem, packing(problem, unit, members)));
    }

private:
    std::vector<int> scoped_;
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_OPTIONAL_ITEM_COST_HPP
