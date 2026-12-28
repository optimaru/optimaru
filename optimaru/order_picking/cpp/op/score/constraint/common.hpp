#ifndef OP_SCORE_CONSTRAINT_COMMON_HPP
#define OP_SCORE_CONSTRAINT_COMMON_HPP

#include <cstdint>
#include <memory>
#include <vector>

#include "op/model/domain.hpp"
#include "op/score/calculation/score_calculator.hpp"
#include "op/score/constraint/trolley_loads.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace op {

// Base of the four constraints. A unit is a trolley and its members are its pick tasks in picking
// order. All four are sums over the trolleys, so there are no globals.
//
// A component must not read the derived fields of a PickTask or the trolley's own list: a move
// preview asks cost() for a list the solution does not hold yet. The four here read TrolleyLoads;
// one of your own walks the `members` it is given.

using DecomposedCalculator = optimaru::DecomposedObjective<OrderPickingSolution>;
using ConstraintAssembly = optimaru::ConstraintAssembly<OrderPickingSolution>;
using OpUnitConstraint = optimaru::UnitConstraint<OrderPickingSolution>;
using OpGlobalConstraint = optimaru::GlobalConstraint<OrderPickingSolution>;

// A component's kDefaultWeight as an integer, for the full recompute in int64. Fails to compile
// when a default weight is not integral or the component is on another level.
template <typename Component, optimaru::Level kLevel>
constexpr std::int64_t integralWeight() {
    static_assert(Component::kDefaultLevel == kLevel,
                  "the full recompute sums this constraint into another level");
    constexpr auto weight = static_cast<std::int64_t>(Component::kDefaultWeight);
    static_assert(weight == Component::kDefaultWeight,
                  "the full recompute assumes integral default weights");
    return weight;
}
template <typename Component>
constexpr std::int64_t kHardWeight = integralWeight<Component, optimaru::Level::Hard>();
template <typename Component>
constexpr std::int64_t kSoftWeight = integralWeight<Component, optimaru::Level::Soft>();

namespace detail {

// A component whose raw cost is read off a trolley's figures (TrolleyLoads): Cost::of() gives both
// cost() and the preview of a move.
template <typename Cost>
struct TrolleyLoadsConstraint : OpUnitConstraint {
    using OpUnitConstraint::OpUnitConstraint;

    const char* shared_context_key() const override { return TrolleyLoads::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TrolleyLoads>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        loads_ = &optimaru::shared_context_as<TrolleyLoads>(context);
    }
    void on_reset(const OrderPickingSolution& solution) override { loads_->prepare(solution); }

    double cost(const OrderPickingSolution& solution, int unit,
                const std::vector<int>& members) const override {
        return static_cast<double>(
                Cost::of(solution.trolleys[unit], loads_->holding(unit, members)));
    }
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const OrderPickingSolution& solution, int unit,
                        const optimaru::ListPiece* pieces, int count, double& out) const override {
        out = static_cast<double>(
                Cost::of(solution.trolleys[unit], loads_->candidate(unit, pieces, count)));
        return true;
    }

private:
    TrolleyLoads* loads_ = nullptr;
};

}  // namespace detail

}  // namespace op

#endif  // OP_SCORE_CONSTRAINT_COMMON_HPP
