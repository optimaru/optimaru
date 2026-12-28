#ifndef CL_SCORE_CONSTRAINT_SHIPPING_COST_HPP
#define CL_SCORE_CONSTRAINT_SHIPPING_COST_HPP

#include <cstddef>
#include <vector>

#include "cl/score/constraint/common.hpp"

namespace cl {

// What the containers in use cost to ship. Per container with a placed item: the price of its
// billed weight in the rate table of its zone, max(placed weight + tareWeight, ceil(volume /
// dimDivisor)). Evaluates nothing without rate tables.
//
// The moves that compare containers weigh it against usedContainerCost in the same way
// (ContainerPricing).
struct ShippingCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit ShippingCost(double weight = kDefaultWeight)
        : PackedConstraint("shippingCost", weight, kDefaultLevel) {}

    void on_reset(const ContainerLoadingProblem& problem) override {
        PackedConstraint::on_reset(problem);
        scoped_.clear();
        if (!problem.rateTables.empty()) {
            for (std::size_t c = 0; c < problem.containers.size(); ++c)
                scoped_.push_back(static_cast<int>(c));
        }
    }
    const std::vector<int>* scoped_units() const override { return &scoped_; }

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (problem.rateTables.empty() || members.empty()) return 0.0;
        const Packing& packed = packing(problem, unit, members);
        if (packed.boxes.empty()) return 0.0;
        return problem.shippingPrice(unit, packed.loadedWeight);
    }

private:
    std::vector<int> scoped_;
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_SHIPPING_COST_HPP
