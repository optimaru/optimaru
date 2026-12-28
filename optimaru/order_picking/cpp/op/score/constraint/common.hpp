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

// ---------------------------------------------------------------------------
// Constraint components
// ---------------------------------------------------------------------------
// The four constraints of this use case, one small component each on the
// engine's DecomposedObjective. Every solve scores on an assembly of them:
// the default one (addDefaultConstraints) or the caller's picks.
//
// Unit choice: with the sequence shape the calculator's unit is one list,
// i.e. one trolley; members are its pick tasks IN PICKING ORDER. This domain
// decomposes perfectly: all four rules are per-trolley sums, so every
// component is a UnitConstraint and there is no GlobalConstraint at all,
// including orderSplitByTrolleyCost, because "how many trolleys carry
// this order" summed over orders is the same number as "how many distinct
// orders sit on this trolley" summed over trolleys.
//
// A component never reads the PickTask derived fields (trolleyIndex,
// previousPickTask, nextPickTask): the built-in ones read
// detail::TrolleyLoads, which keeps the walk and the orders of every trolley
// for all four, and a component of one's own walks the `members` it is given.
// The sequence path re-costs a touched list whole, so no delta contract is
// needed; a move preview asks cost() for a list the solution does not hold
// yet, so a component does not read the trolley's own list.
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/adding-a-cost.md. The full recompute, ScoreCalculator, reads the same
// kDefaultWeight constants, so the default assembly scores bit-for-bit like
// ScoreCalculator::score. orderSplitByTrolleyCost is the one cost that is not
// 0 without a violation: it counts every (order, trolley) pair, so it is 0
// only without assigned picks.

using DecomposedCalculator = optimaru::DecomposedObjective<OrderPickingSolution>;
using ConstraintAssembly = optimaru::ConstraintAssembly<OrderPickingSolution>;
using OpUnitConstraint = optimaru::UnitConstraint<OrderPickingSolution>;
using OpGlobalConstraint = optimaru::GlobalConstraint<OrderPickingSolution>;

// A component's kDefaultWeight as an exact integer, for the full recompute
// (ScoreCalculator), which is the default assembly computed in int64. Fails to
// compile if a default weight stops being integral or if a component leaves
// the level the recompute sums it into.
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

// A component whose raw cost is read off a trolley's figures (TrolleyLoads):
// its cost() and its answer to a move preview are Cost::of() them.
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
