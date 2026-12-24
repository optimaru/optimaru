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

// Optional compiled delta group. Constraints with the same structural key are
// collected automatically at reset; groups of two or more replace their
// individual delta_cost() calls with one evaluate() call. The group must write
// one raw marginal cost to `deltas[index]` for every index it owns.
// has_integral_raw_deltas() = every delta it writes is a whole number (counts,
// minutes): the objective then folds hard members at an integral weight
// directly, and keeps members whose shaping jumps at 0 (shaping_jumps_at_zero)
// on the group path, since whole deltas below 2^53 accumulate exactly.
template <typename Solution>
struct UnitConstraintDeltaGroup {
    virtual ~UnitConstraintDeltaGroup() = default;
    virtual void add(std::size_t index, const UnitConstraint<Solution>& constraint) = 0;
    virtual const std::vector<std::size_t>& indexes() const = 0;
    virtual bool is_beneficial() const { return true; }
    virtual bool has_integral_raw_deltas() const { return false; }
    // UnitConstraint::supports_change_preview() for the whole group: evaluate()
    // may be asked about a change that has not been made. Default: no.
    virtual bool supports_change_preview() const { return false; }
    virtual void on_reset(const Solution& solution) = 0;
    // The raw delta of every member constraint for `entity` joining or leaving
    // `unit`. A group that does not answer previews is asked exactly once per
    // join and leave, the undoing of a rejected move included, so it may keep
    // counts of its own here; one that does answer them must only read.
    virtual void evaluate(const Solution& solution, int unit, const std::vector<int>& members,
                          int entity, double* deltas) = 0;
};

// A cost that is a sum of independent per-unit terms. The exponent, offset
// and clip shape each unit's raw cost before the weight (shape_cost), every
// unit the constraint evaluates (all of them, or its scoped_units()).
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

    // Called once per rebuild, before any cost()/delta_cost().
    // Override to precompute lookup tables from the (prepared) solution —
    // e.g. per-(unit, entity) cost terms — so the per-move evaluations become
    // plain array reads. Default: nothing.
    virtual void on_reset(const Solution& /*solution*/) {}

    // The unit's current cost, recomputed from scratch whenever the unit is
    // touched. Must not read state outside (solution, unit, members): in
    // particular no derived values of the solution, since a move preview
    // (sequence shape) evaluates candidate members BEFORE the move, when the
    // derived values still describe the old lists.
    virtual double cost(const Solution& solution, int unit,
                        const std::vector<int>& members) const = 0;

    // Optional incremental contract (assignment shape): when supports_delta() is
    // true, a member joining or leaving a unit is folded into the cached raw
    // cost as `raw ± delta_cost(...)` instead of re-running cost() over the
    // whole unit — O(members) or O(1) per move instead of O(members^2) for
    // pairwise costs. Shaping (exponent) and weight are applied on top of the
    // raw aggregate, so shaped constraints keep the fast path too. One
    // exception: an instance whose shaping jumps at 0 (the threshold with a
    // negative offset, shaping_jumps_at_zero) is re-costed with cost() instead,
    // since a rounding residue of the accumulated raw would be charged in
    // full; only a compiled group with integral raw deltas, which accumulate
    // exactly, keeps it on the delta path.
    //
    // delta_cost returns the marginal raw cost of `entity` belonging to the
    // unit given the OTHER members: implementations iterating `members` must
    // skip `entity` itself, which may or may not be present (it already is
    // right after a join, no longer after a leave). The contract is exactness:
    //   cost(members ∪ {entity}) - cost(members \ {entity}) == delta_cost(...)
    // which holds whenever cost() is a sum of per-member and per-pair terms.
    virtual bool supports_delta() const { return sums_member_facts(); }
    virtual double delta_cost(const Solution& /*solution*/, int /*unit*/,
                              const std::vector<int>& /*members*/, int /*entity*/) const {
        return 0.0;
    }
    // Optional (assignment shape): the cost is one term per member, and
    // delta_cost() is that term: it follows from the problem's facts, the
    // unit and the entity, whoever else is in the unit and whatever the plan
    // holds. Answering true is all such a constraint does to be cheap: the
    // objective then looks up every term once, at the first trial of a solve,
    // and adds the weighted terms of all these constraints into one table per
    // (entity, unit), so ten of them cost a move what one does
    // (DecomposedObjective::build_fact_table). It also stands for the three
    // capabilities a term like this always has: a delta, a change preview and
    // a batch preview. Default: no.
    virtual bool sums_member_facts() const { return false; }
    // Optional, next to a delta: whether cost() itself takes constant time
    // (it reads what a shared context keeps per unit, or only whether anybody
    // is there). A change that is made then runs cost() on each unit it
    // touches, and a batch (a move of many entities) once per unit at its
    // end instead of a delta per entity; delta_cost() still prices the
    // previews. Default: no.
    virtual bool cost_is_constant_time() const { return false; }
    // Optional (assignment shape): whether delta_cost() may be asked about a
    // change that has NOT been made: the objective then prices a candidate
    // change as the delta of the unit the entity would leave (it is still
    // among `members`) and of the unit it would join (it is not yet), and
    // writes nothing (Objective::preview_change). Answer true when the delta
    // follows from its arguments and reads neither the entity's own assignment
    // (the solution, and any shared context, still hold the old one) nor
    // anything derived from it. One constraint at a non-zero weight that
    // answers false makes the engine apply and undo every change. Default: no.
    virtual bool supports_change_preview() const { return sums_member_facts(); }

    // Optional, for a batch of changes that has not been made: whether
    // batch_delta_cost() says how much the raw cost of a unit changes when the
    // members of `batch` leave and join it, under the rules of
    // supports_change_preview(). The default sums delta_cost() over them,
    // which is right for a cost that is one term per member, whoever else is
    // there: such a constraint only answers true. The objective prices a swap
    // and a move of many entities this way when every constraint at a non-zero
    // weight can (Objective::preview_batch). Default: no.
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

    // Optional (assignment shape): the places where the constraint is violated
    // and who is behind them (violation_source.hpp), kept current like the
    // cost, for violation-guided moves. Asked after each reset, and read only
    // while the constraint is hard at a non-zero weight. It must live as long
    // as the constraint's objective. Default: none.
    virtual const ViolationSource* violation_source() const { return nullptr; }

    // Optional sequence shape piecewise preview contract. The objective serves the
    // engine's move previews (see Objective) by re-costing
    // the touched lists on their candidate contents; by default it writes
    // the candidate list out and asks cost(), O(list) per constraint. A
    // constraint whose cost is a function of per-element quantities summed
    // along the list (load, service time, driving time between neighbours)
    // answers instead from prefix sums it keeps per list, in O(pieces):
    // piecewise_cost() receives the candidate list as runs of the current
    // lists (see ListPiece) and returns what cost() would return for the
    // written-out list. Return false to decline one call (a bound the sums
    // cannot settle): the objective then materializes the list and asks
    // cost(). The sums live in a SharedConstraintContext refreshed through
    // its on_list_changed() hook, so several components share one refresh.
    // ScoreChecks::Full checks every preview against the applied score. An instance
    // whose shaping jumps at 0 (shaping_jumps_at_zero) is never asked: sums can
    // round where cost() does not, so its previews always run cost() on the
    // written-out list, which is exactly what the applied path computes.
    virtual bool supports_piecewise_preview() const { return false; }
    virtual bool piecewise_cost(const Solution& /*solution*/, int /*unit*/,
                                const ListPiece* /*pieces*/, int /*count*/, double& /*out*/) const {
        return false;
    }

    // Optional unit-scope contract. Default nullptr = "may be non-zero for ANY
    // unit", so the objective re-costs it on every touched unit. Return the
    // explicit list of unit indices it can contribute to when the constraint is
    // scoped to a subset (e.g. a per-worker rule): the objective then visits it
    // only for those units and skips it everywhere else. The skip is exact ONLY
    // if cost()/delta_cost() are guaranteed 0 for every unit not in the list.
    // The list is read as a set: a unit it names more than once is evaluated
    // once, and an index that is no unit is ignored.
    //
    // The list is also the set of units the constraint EVALUATES (nullptr =
    // every unit): the literal offset formula (clip = false) charges
    // shape_cost(0 - offset) to an evaluated unit whose raw cost is 0 and
    // nothing to a unit outside the scope. constraint_costs() reports the set
    // (`units`), so the Python mirror and the CP-SAT references charge the
    // same units.
    virtual const std::vector<int>* scoped_units() const { return nullptr; }

    // The units constraint_costs() reports as the scope (`units`): by default scoped_units().
    // A constraint whose scope leaves out units where it costs 0 whatever their members (a
    // limit those units do not set) reports its whole scope here instead, so a re-scoring with
    // a literal offset (clip = false) charges the same units as it would have evaluated.
    virtual const std::vector<int>* reported_units() const { return scoped_units(); }

    // Whether the cost can differ between two lists that lists_alike (solution_traits.hpp) calls
    // alike, i.e. whether the constraint reads anything of a list beyond what lists_alike
    // compares (a list's id, a table keyed by it). The objective groups the alike empty lists
    // only when no constraint at a non-zero weight answers true; true, the default, is always
    // safe.
    virtual bool tells_alike_lists_apart() const { return true; }

    // Optional sign contract. A cost is >= 0 by the sign convention, a
    // reward's <= 0. Return true when, on `solution`'s data, this
    // constraint's raw cost can also be negative although it is not a reward
    // (a signed objective over data that is not validated >= 0): the
    // objective then refuses it, at reset, on a level that counts toward the
    // hard score (SignedCostLevelError), as it refuses a hard reward, and
    // constraint_costs() reports it (`signed_cost`). Asked at reset only while
    // the instance sits on such a level, and by constraint_costs(); it reads
    // the problem's facts, not the assignment.
    virtual bool raw_cost_can_be_negative(const Solution& /*solution*/) const { return false; }

    // Optional structural grouping contract. Constraints returning the same
    // non-empty key are compiled into one delta evaluator when at least two
    // compatible constraints are present. Metadata (weight, level, exponent,
    // offset, clip) remains objective-owned and therefore fully customizable.
    virtual const char* delta_group_key() const { return nullptr; }
    virtual std::unique_ptr<UnitConstraintDeltaGroup<Solution>> create_delta_group() const {
        return nullptr;
    }

    // Optional shared-context contract. Constraints returning the same key
    // receive one context owned by this objective instance.
    virtual const char* shared_context_key() const { return nullptr; }
    virtual std::unique_ptr<SharedConstraintContext> create_shared_context() const {
        return nullptr;
    }
    virtual void bind_shared_context(SharedConstraintContext& /*context*/) {}

    // sequence shape, optional: the id under which this component's shared
    // context answers its piecewise cost together with its other components
    // (SharedConstraintContext::preview_unit), or -1 (the default): the
    // objective asks piecewise_cost(). Sampled at reset, after on_reset().
    virtual int preview_term() const { return -1; }
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_UNIT_CONSTRAINT_HPP
