// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_UNIT_CONSTRAINT_HPP
#define OPTIMARU_SCORE_CONSTRAINT_UNIT_CONSTRAINT_HPP

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/levels.hpp"
#include "optimaru/score/constraint/constraint_metadata.hpp"
#include "optimaru/score/constraint/preview_pieces.hpp"
#include "optimaru/score/constraint/violation_source.hpp"
#include "optimaru/score/constraint/shared_constraint_context.hpp"

namespace optimaru {

template <typename Solution>
struct UnitConstraint;

// The members a batch of changes takes out of a unit and puts into it.
struct UnitBatch {
    const int* left;
    int left_count;
    const int* joined;
    int joined_count;
};

// Optional: one evaluate() call in place of the delta_cost() calls of all constraints with the same
// delta_group_key() (two or more). It must write a raw delta to `deltas[index]` for every index it
// owns. has_integral_raw_deltas(): every delta is a whole number (counts, minutes), which lets the
// objective fold hard members directly.
template <typename Solution>
struct UnitConstraintDeltaGroup {
    virtual ~UnitConstraintDeltaGroup() = default;
    virtual void add(std::size_t index, const UnitConstraint<Solution>& constraint) = 0;
    virtual const std::vector<std::size_t>& indexes() const = 0;
    virtual bool is_beneficial() const { return true; }
    virtual bool has_integral_raw_deltas() const { return false; }
    // UnitConstraint::supports_change_preview() for the whole group.
    virtual bool supports_change_preview() const { return false; }
    virtual void on_reset(const Solution& solution) = 0;
    // The raw delta of every member constraint for `entity` joining or leaving `unit`. A group that
    // does not answer previews is asked exactly once per join and leave, undoing a rejected move
    // included, so it may keep counts here; one that does must only read.
    virtual void evaluate(const Solution& solution, int unit, const std::vector<int>& members,
                          int entity, double* deltas) = 0;
};

// A cost that is a sum of independent per-unit terms. The exponent, offset and clip shape each
// unit's raw cost before the weight (shape_cost).
//
//   struct FacilityCapacityCost final : optimaru::UnitConstraint<Problem> {
//       static constexpr double kDefaultWeight = 1.0;
//       static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
//       explicit FacilityCapacityCost(double weight = kDefaultWeight)
//           : UnitConstraint("facilityCapacityCost", weight, kDefaultLevel) {}
//       ...
//   };
template <typename Solution>
struct UnitConstraint : ConstraintMetadata {
    UnitConstraint(std::string constraint_name, double constraint_weight, Level constraint_level)
        : ConstraintMetadata(std::move(constraint_name), constraint_weight, constraint_level) {}
    virtual ~UnitConstraint() = default;

    // Called once per rebuild, before any cost()/delta_cost(): the place to precompute lookup
    // tables.
    virtual void on_reset(const Solution& /*solution*/) {}

    // The unit's cost from scratch. Must read only (solution facts, unit, members), no derived
    // values: a move preview (sequence shape) asks about candidate members before the move is made.
    virtual double cost(const Solution& solution, int unit,
                        const std::vector<int>& members) const = 0;

    // Optional (assignment shape): a member joining or leaving is folded in as `raw ±
    // delta_cost(...)` instead of running cost() on the whole unit. Shaping and weight are applied
    // to the raw sum. An instance whose shaping jumps at 0 (shaping_jumps_at_zero) is costed with
    // cost() all the same.
    //
    // delta_cost returns the raw cost `entity` adds to the unit given the OTHER members. `members`
    // may or may not contain `entity`, so skip it. It must be exact:
    //   cost(members ∪ {entity}) - cost(members \ {entity}) == delta_cost(...)
    // which holds whenever cost() is a sum of per-member and per-pair terms.
    virtual bool supports_delta() const { return sums_member_facts(); }
    virtual double delta_cost(const Solution& /*solution*/, int /*unit*/,
                              const std::vector<int>& /*members*/, int /*entity*/) const {
        return 0.0;
    }
    // Optional (assignment shape): the cost is one term per member, which depends only on the
    // problem's facts, the unit and the entity; delta_cost() is that term. The objective then adds
    // up all such constraints in one table per (entity, unit), so ten of them cost a move what one
    // does. Implies a delta, a change preview and a batch preview.
    virtual bool sums_member_facts() const { return false; }
    // Optional, next to a delta: cost() itself takes constant time (it reads what a shared context
    // keeps). An applied change then runs cost() once per touched unit; delta_cost() still prices
    // the previews.
    virtual bool cost_is_constant_time() const { return false; }
    // Optional (assignment shape): delta_cost() may be asked about a change that has NOT been made:
    // of the unit the entity would leave (it is still in `members`) and of the one it would join
    // (it is not yet). Answer true only when the delta reads neither the entity's own assignment
    // nor anything derived from it. One constraint with a weight that answers false makes the
    // engine apply and undo every change.
    virtual bool supports_change_preview() const { return sums_member_facts(); }

    // Optional, the same for a batch: how the raw cost changes when the members of `batch` leave
    // and join. The default sums delta_cost(), which is right for a cost that is one term per
    // member; such a constraint only answers true.
    virtual bool supports_batch_preview() const { return sums_member_facts(); }
    virtual double batch_delta_cost(const Solution& solution, int unit,
                                    const std::vector<int>& members, const UnitBatch& batch) const {
        double change = 0.0;
        for (int i = 0; i < batch.left_count; ++i)
            change -= delta_cost(solution, unit, members, batch.left[i]);
        for (int i = 0; i < batch.joined_count; ++i)
            change += delta_cost(solution, unit, members, batch.joined[i]);
        return change;
    }

    // Optional (assignment shape): where the constraint is violated and by whom
    // (violation_source.hpp), kept current like the cost, for violation-guided moves. Read only
    // while the constraint is hard with a weight. Must live as long as the constraint's objective.
    virtual const ViolationSource* violation_source() const { return nullptr; }

    // Optional (sequence shape): price a candidate list without writing it out. For a cost of
    // quantities summed along the list (load, driving time), piecewise_cost() gets the list as runs
    // of the current ones (ListPiece) and answers from prefix sums in O(pieces), exactly what
    // cost() would return. Return false to have cost() asked on the written-out list. Keep the sums
    // in a SharedConstraintContext (on_list_changed()). Never asked of an instance whose shaping
    // jumps at 0, because sums can round.
    virtual bool supports_piecewise_preview() const { return false; }
    virtual bool piecewise_cost(const Solution& /*solution*/, int /*unit*/,
                                const ListPiece* /*pieces*/, int /*count*/, double& /*out*/) const {
        return false;
    }

    // Optional: the only units this constraint can cost (a per-worker rule, say), which it is then
    // visited for; nullptr (the default) = any unit. cost()/delta_cost() must be 0 everywhere else.
    // Duplicates and indexes that are no unit are ignored.
    //
    // These are also the units it EVALUATES: the literal offset formula (clip = false) charges an
    // evaluated unit even at raw cost 0. constraint_costs() reports the set (`units`).
    virtual const std::vector<int>* scoped_units() const { return nullptr; }

    // The units constraint_costs() reports as the scope. A constraint whose scoped_units() leaves
    // out units that always cost 0 reports its whole scope here, so that re-pricing with a literal
    // offset charges the same units.
    virtual const std::vector<int>* reported_units() const { return scoped_units(); }

    // Whether the cost can differ between two lists that lists_alike (solution_traits.hpp) calls
    // alike, because it reads something else of a list (its id, a table keyed by it). true is
    // always safe.
    virtual bool tells_alike_lists_apart() const { return true; }

    // Whether, on `solution`'s data, the raw cost can be negative although this is no reward (an
    // objective over data not validated >= 0). The objective then refuses it on a level that counts
    // toward the hard score (SignedCostLevelError), and constraint_costs() reports it as
    // `signed_cost`. Reads the problem's facts, not the assignment.
    virtual bool raw_cost_can_be_negative(const Solution& /*solution*/) const { return false; }

    // Optional: constraints returning the same non-empty key share one compiled delta evaluator
    // when there are at least two. Their weights, levels and shaping stay their own.
    virtual const char* delta_group_key() const { return nullptr; }
    virtual std::unique_ptr<UnitConstraintDeltaGroup<Solution>> create_delta_group() const {
        return nullptr;
    }

    // Optional: constraints returning the same key share one context, owned by the objective.
    virtual const char* shared_context_key() const { return nullptr; }
    virtual std::unique_ptr<SharedConstraintContext> create_shared_context() const {
        return nullptr;
    }
    virtual void bind_shared_context(SharedConstraintContext& /*context*/) {}

    // Sequence shape, optional: the id under which the shared context answers this component's
    // piecewise cost together with the others (SharedConstraintContext::preview_unit), or -1 for
    // piecewise_cost(). Sampled at reset, after on_reset().
    virtual int preview_term() const { return -1; }
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_UNIT_CONSTRAINT_HPP
