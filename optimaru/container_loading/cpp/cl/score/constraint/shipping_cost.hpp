#ifndef CL_SCORE_CONSTRAINT_SHIPPING_COST_HPP
#define CL_SCORE_CONSTRAINT_SHIPPING_COST_HPP

#include <cstddef>
#include <vector>

#include "cl/score/constraint/common.hpp"

namespace cl {

// Soft, weight 0 (opt-in): shippingCost -- what the containers in use cost to
// ship. Raw cost per container holding a placed item = the price, in the rate
// table of its zone, of its billed weight: the weight of its placed items
// plus its tareWeight, or its dimensional weight (ceil(volume / dimDivisor))
// when that is more. 0 for a container that holds no placed item, and 0
// everywhere without rate tables.
//
// It shares the soft level with usedContainerCost, so its weight says what
// one unit of money is worth against one unit of container cost; the moves
// that compare containers weigh both the same way (ContainerPricing). Scoped
// (scoped_units()) to every container when there are rate tables, and to none
// otherwise.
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
