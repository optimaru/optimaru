// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_GLOBAL_CONSTRAINT_HPP
#define OPTIMARU_SCORE_CONSTRAINT_GLOBAL_CONSTRAINT_HPP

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
#include "optimaru/score/constraint/shared_constraint_context.hpp"
#include "optimaru/score/constraint/violation_source.hpp"

namespace optimaru {

// One entity of a batch of changes: the unit it leaves and the one it joins
// (either may be -1, not both).
struct EntityMove {
    int entity;
    int from_unit;
    int to_unit;
};

// A cost that does NOT decompose per unit (a statistic across units, e.g.
// load balancing). It maintains its own aggregates: notified once per touched
// unit, asked for the closed-form total at scoring time. The exponent, offset
// and clip shape that single total.
//
// The objective never accumulates a global's total: it asks cost() (or
// preview_cost()) at every score, so the total is exactly what the global's
// own aggregates give. That matters for a threshold with a negative offset,
// whose shaping jumps at 0 (shaping_jumps_at_zero): a global whose total can be
// fractional should not keep it as a running sum of real-valued differences,
// or a total that should be 0 may carry a rounding residue that is charged
// the whole |offset|^exponent. Integral aggregates (counts, int64 sums) and
// totals recomputed from the members are exact; every global in this
// repository's use cases is one of those.
template <typename Solution>
struct GlobalConstraint : ConstraintMetadata {
    GlobalConstraint(std::string constraint_name, double constraint_weight, Level constraint_level)
        : ConstraintMetadata(std::move(constraint_name), constraint_weight, constraint_level) {}
    virtual ~GlobalConstraint() = default;

    virtual void reset(const Solution& solution,
                       const std::vector<std::vector<int>>& members_per_unit) = 0;
    virtual void on_unit_changed(const Solution& solution, int unit,
                                 const std::vector<int>& members) = 0;
    // Optional assignment-variable fast path. When enabled, the objective sends
    // every join/leave directly (including inside a composite batch), avoiding
    // a full-unit diff/copy for global aggregates that can update in O(1).
    virtual bool supports_member_change() const { return false; }
    virtual void on_member_changed(const Solution& solution, int unit,
                                   const std::vector<int>& members, int /*entity*/,
                                   bool /*joined*/) {
        on_unit_changed(solution, unit, members);
    }
    // With supports_member_change(): an entity that moves from one unit to
    // another (both >= 0) comes as this one call, made once both units'
    // members are updated, instead of a leave and a join. The default makes
    // those two calls, the leave first, but both after the join is applied:
    // the entity is already in to_members, and the shared contexts have heard
    // the join too. A global whose update for the two is one pass (the
    // entity's neighbours, say) overrides it to make that pass once.
    virtual void on_member_moved(const Solution& solution, int entity, int from_unit,
                                 const std::vector<int>& from_members, int to_unit,
                                 const std::vector<int>& to_members) {
        on_member_changed(solution, from_unit, from_members, entity, /*joined=*/false);
        on_member_changed(solution, to_unit, to_members, entity, /*joined=*/true);
    }
    virtual double cost() const = 0;

    // Optional (assignment shape): the raw cost with `entity` in `to_unit`
    // instead of `from_unit` (either may be -1, not both, and they differ),
    // before any such change: exactly what cost() would return after it.
    // Nothing may change but scratch. With every global at a non-zero weight
    // and every unit constraint (supports_change_preview) able to, the
    // objective prices candidate changes without applying them. Sampled at
    // reset. Default: no.
    virtual bool supports_change_preview() const { return false; }
    virtual double change_preview_cost(const Solution& /*solution*/, int /*entity*/,
                                       int /*from_unit*/, int /*to_unit*/) const {
        return cost();
    }

    // Optional (assignment shape), on top of supports_change_preview(): the raw
    // cost once every one of `moves` is made (a swap, a move that empties a
    // unit), before any of them is: exactly what cost() would return after.
    // Every entity is there once, with from_unit != to_unit. Default: no.
    virtual bool supports_batch_preview() const { return false; }
    virtual double batch_preview_cost(const Solution& /*solution*/, const EntityMove* /*moves*/,
                                      int /*count*/) const {
        return cost();
    }

    // Optional: where the raw cost is kept. A global whose raw cost is an
    // integer that something keeps current as the solution changes, with no
    // call needed (a shared context's tally, say), returns its address and a
    // sign of 1 or -1 (a reward), so that cost() == sign * *value at every
    // score. The score then reads the value instead of calling cost(), and
    // reuses the shaped, weighted contribution while the value is unchanged;
    // the sum keeps its order, so the score is the same bit for bit. The
    // address must stay valid as long as the global belongs to the objective.
    // A raw cost computed when asked (a lazy view) must not use it. Default:
    // none, and cost() is asked at every score.
    //
    // `previewed`, optional, needs a shared context that answers
    // SharedConstraintContext::preview_moves(): the address where that call
    // leaves what `value` will hold after the moves, so that sign * *previewed
    // is what change_preview_cost() and batch_preview_cost() return. When
    // every global has a source and a whole weight below 2^20 with no shaping,
    // a preview is then one call to the context and one integer sum.
    struct RawSource {
        const std::int64_t* value = nullptr;
        std::int64_t sign = 1;
        const std::int64_t* previewed = nullptr;
    };
    virtual RawSource raw_source() const { return {}; }

    // Optional weight-0 contract. A global left at weight 0 (an opt-in
    // objective that is off) adds nothing to the score, but by default the
    // objective keeps sending it every change: a global may serve more than
    // its own cost (aggregates that a move source or another component
    // reads). Return true when nothing but this global's own cost() reads
    // what it keeps and reset() rebuilds all of it from (solution, members):
    // the objective then sends it no change while its weight is 0, does not
    // ask its cost() for a score, and resets it on the current members before
    // constraint_costs() reports its raw cost. That reset can come at any
    // point between two changes, inside an open batch or trial too, and must
    // leave nothing behind that a later change relies on. So a global that
    // keeps state in a shared context (shared_context_key) other components
    // read may declare this only if its reset() does not change that
    // context. A unit constraint needs no such answer: its cost() is a
    // function of (solution, unit, members), so the objective leaves every
    // unit constraint at weight 0 out of its moves (compile_unit_dispatch).
    virtual bool idle_at_weight_zero() const { return false; }

    // Optional: true when everything this global's cost() reads lives in its
    // shared context (shared_context_key) and that context hears every change
    // itself: SharedConstraintContext::hears_member_changes on an assignment,
    // on_list_changed (which every context hears) on a sequence. The
    // objective then sends this global no change at all; it still resets it
    // and asks its cost(). Twenty globals that select their term out of one
    // shared view cost one notification per change instead of twenty. A
    // global that answers true without such a context is refused at reset.
    virtual bool notified_through_context() const { return false; }

    // Whether the cost can differ between two lists that lists_alike (solution_traits.hpp) calls
    // alike, i.e. whether the constraint reads anything of a list beyond what lists_alike
    // compares (a list's id, a table keyed by it). The objective groups the alike empty lists
    // only when no constraint at a non-zero weight answers true; true, the default, is always
    // safe.
    virtual bool tells_alike_lists_apart() const { return true; }

    // Optional (assignment shape): the places where the constraint is violated
    // and who is behind them (violation_source.hpp), kept current like the
    // cost, for violation-guided moves. Asked after each reset, and read only
    // while the constraint is hard at a non-zero weight. It must live as long
    // as the constraint's objective. Default: none.
    virtual const ViolationSource* violation_source() const { return nullptr; }

    // The sign contract of UnitConstraint::raw_cost_can_be_negative, for the
    // single total.
    virtual bool raw_cost_can_be_negative(const Solution& /*solution*/) const { return false; }

    // Optional sequence shape preview contract. The objective serves the engine's
    // move previews (see Objective) by re-costing the touched
    // lists on their candidate contents; a global constraint takes part by
    // answering what cost() WOULD be if each `changes[i].unit` held
    // `*changes[i].members` instead of its current members (at most two units
    // for the built-in moves), without mutating itself. The objective serves
    // previews only when every global in the assembly supports them; one that
    // does not switches the whole assembly back to apply/score/undo.
    virtual bool supports_preview() const { return false; }
    virtual double preview_cost(const Solution& /*solution*/, const PreviewedUnit* /*changes*/,
                                int /*count*/) const {
        return cost();
    }
    // Optional: true when, on the solution reset() was given, cost() is 0 and
    // stays 0 whatever the units come to hold, until the next reset (a rule
    // over groups on a plan that has no group). Sampled after reset(); a move
    // preview then leaves the constraint out while its shaping gives 0 for a
    // raw 0.
    virtual bool costs_nothing() const { return false; }
    // sequence shape, optional: a cost that is a sum over the units,
    //   cost() == constant + preview_part_factor() * (sum of every unit's part),
    // where a unit's part is a term of the constraint's shared context
    // (preview_part_term(), -1 = not such a cost) and preview_unit_parts()
    // holds every unit's part as it stands (kept current by the constraint;
    // the array is read again after each reset). A preview then reads the
    // candidate units' parts from the shared context's one pass over them
    // (SharedConstraintContext::preview_unit) and does not ask this
    // constraint at all. Sampled after reset().
    virtual int preview_part_term() const { return -1; }
    virtual double preview_part_factor() const { return 1.0; }
    virtual const std::int64_t* preview_unit_parts() const { return nullptr; }
    // The piecewise form of the same answer (see UnitConstraint::
    // piecewise_cost): read `changes[i].pieces` instead of `*changes[i].members`,
    // which is null until some constraint needs it. Return false to fall back
    // to preview_cost() on the materialized members for this one call.
    virtual bool supports_piecewise_preview() const { return false; }
    virtual bool piecewise_preview_cost(const Solution& /*solution*/,
                                        const PreviewedUnit* /*changes*/, int /*count*/,
                                        double& /*out*/) const {
        return false;
    }

    // Optional shared-context contract, the same one UnitConstraint has:
    // constraints returning the same key receive one context owned by this
    // objective instance. The typical use here is a projection several
    // globals read but none owns — e.g. a per-score recompute that all of
    // them select their own term out of.
    virtual const char* shared_context_key() const { return nullptr; }
    virtual std::unique_ptr<SharedConstraintContext> create_shared_context() const {
        return nullptr;
    }
    virtual void bind_shared_context(SharedConstraintContext& /*context*/) {}
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_GLOBAL_CONSTRAINT_HPP
