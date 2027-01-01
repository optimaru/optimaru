// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_UNIT_LOADS_HPP
#define OPTIMARU_SCORE_CONSTRAINT_UNIT_LOADS_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/constraint/unit_constraint.hpp"

namespace optimaru {

// The load of every unit, one whole number per entity summed over its members: demand per facility,
// weight per bin. A shared context (assignment shape) that hears joins and leaves itself, which
// gives a cost that is a function of the load an O(1) delta.
//
// A domain derives from it, names a `kKey` and calls reset() from reset_once(); LoadConstraint
// below does the rest:
//
//     class FacilityLoads final : public optimaru::UnitLoads {
//     public:
//         static constexpr const char* kKey = "fl.loads";
//         void reset_once(const Problem& problem) {
//             if (!claim_reset()) return;
//             reset(problem.facilityCount(), problem.consumerCount(),
//                   [&](int consumer) { return problem.consumers[consumer].demand; },
//                   [&](int consumer) { return problem.consumers[consumer].facility; });
//         }
//     };
class UnitLoads : public ResetOnceContext {
public:
    // What `unit` carries without `entity`, whether or not `entity` is counted there now.
    std::int64_t load_without(int unit, int entity) const {
        return loads_[unit] - (placed_[entity] == unit ? amounts_[entity] : 0);
    }
    std::int64_t load(int unit) const { return loads_[unit]; }
    std::int64_t amount(int entity) const { return amounts_[entity]; }

    bool hears_member_changes() const override { return true; }
    // A join first takes the entity out of the unit it is counted in, and a leave counts only while
    // it is counted there, so the join and leave of one move may come in either order.
    void on_member_changed(int unit, int entity, bool joined) override {
        int& placed = placed_[entity];
        if (!joined) {
            if (placed != unit) return;
            loads_[unit] -= amounts_[entity];
            placed = -1;
            return;
        }
        if (placed >= 0) loads_[placed] -= amounts_[entity];
        loads_[unit] += amounts_[entity];
        placed = unit;
    }

protected:
    // `amount_of(entity)`: the entity's whole number. `unit_of(entity)`: its unit now, or -1.
    template <typename AmountOf, typename UnitOf>
    void reset(int units, int entities, AmountOf&& amount_of, UnitOf&& unit_of) {
        loads_.assign(static_cast<std::size_t>(units), 0);
        amounts_.resize(static_cast<std::size_t>(entities));
        placed_.resize(static_cast<std::size_t>(entities));
        for (int entity = 0; entity < entities; ++entity) {
            amounts_[entity] = amount_of(entity);
            placed_[entity] = unit_of(entity);
            if (placed_[entity] >= 0) loads_[placed_[entity]] += amounts_[entity];
        }
    }

private:
    std::vector<std::int64_t> loads_;    // by unit
    std::vector<std::int64_t> amounts_;  // by entity
    std::vector<int> placed_;            // entity -> the unit it is counted in, or -1
};

// A unit constraint whose raw cost is a function of the unit's load, read from `Loads`, a UnitLoads
// with a kKey and a reset_once(solution). The subclass writes load_cost(solution, unit, load), a
// whole number. A unit without members costs 0 and is not asked.
//
//     struct CapacityCost final : LoadConstraint<CapacityCost, Problem, FacilityLoads> {
//         std::int64_t load_cost(const Problem& problem, int unit, std::int64_t load) const {
//             return std::max<std::int64_t>(0, load - problem.facilities[unit].capacity);
//         }
//     };
//
// The class names itself, so that load_cost() is a direct call.
template <typename Derived, typename Solution, typename Loads>
struct LoadConstraint : UnitConstraint<Solution> {
    using UnitConstraint<Solution>::UnitConstraint;
    // Not copyable: a copy would share the bound context.
    LoadConstraint(const LoadConstraint&) = delete;
    LoadConstraint& operator=(const LoadConstraint&) = delete;

    const char* shared_context_key() const override { return Loads::kKey; }
    std::unique_ptr<SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<Loads>();
    }
    void bind_shared_context(SharedConstraintContext& context) override {
        loads_ = &shared_context_as<Loads>(context);
    }
    void on_reset(const Solution& solution) override { loads_->reset_once(solution); }

    double cost(const Solution& solution, int unit,
                const std::vector<int>& members) const override {
        if (members.empty()) return 0.0;
        return static_cast<double>(cost_at(solution, unit, loads_->load(unit)));
    }
    bool cost_is_constant_time() const override { return true; }
    bool supports_delta() const override { return true; }
    double delta_cost(const Solution& solution, int unit, const std::vector<int>& members,
                      int entity) const override {
        const std::int64_t others = loads_->load_without(unit, entity);
        const std::int64_t with = cost_at(solution, unit, others + loads_->amount(entity));
        const bool alone = members.empty() || (members.size() == 1 && members.front() == entity);
        return static_cast<double>(alone ? with : with - cost_at(solution, unit, others));
    }
    bool supports_change_preview() const override { return true; }
    bool supports_batch_preview() const override { return true; }
    double batch_delta_cost(const Solution& solution, int unit, const std::vector<int>& members,
                            const UnitBatch& batch) const override {
        const std::int64_t before = loads_->load(unit);
        std::int64_t after = before;
        for (int i = 0; i < batch.left_count; ++i) after -= loads_->amount(batch.left[i]);
        for (int i = 0; i < batch.joined_count; ++i) after += loads_->amount(batch.joined[i]);
        const int count = static_cast<int>(members.size());
        std::int64_t change = 0;
        if (count > 0) change -= cost_at(solution, unit, before);
        if (count - batch.left_count + batch.joined_count > 0)
            change += cost_at(solution, unit, after);
        return static_cast<double>(change);
    }

private:
    std::int64_t cost_at(const Solution& solution, int unit, std::int64_t load) const {
        return static_cast<const Derived&>(*this).load_cost(solution, unit, load);
    }

    Loads* loads_ = nullptr;
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_UNIT_LOADS_HPP
