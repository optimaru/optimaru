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

// One entity of a batch: the unit it leaves and the one it joins (either may be -1, not both).
struct EntityMove {
    int entity;
    int from_unit;
    int to_unit;
};

// A cost that does NOT decompose per unit (load balancing, say). It keeps its own aggregates and is
// asked for the total at scoring time. The exponent, offset and clip shape that single total.
//
// Keep integral aggregates (counts, int64 sums), or recompute the total from the members. A running
// sum of fractional differences can leave a rounding residue where the total should be 0, and a
// threshold with a negative offset charges that in full (shaping_jumps_at_zero).
template <typename Solution>
struct GlobalConstraint : ConstraintMetadata {
    GlobalConstraint(std::string constraint_name, double constraint_weight, Level constraint_level)
        : ConstraintMetadata(std::move(constraint_name), constraint_weight, constraint_level) {}
    virtual ~GlobalConstraint() = default;

    virtual void reset(const Solution& solution,
                       const std::vector<std::vector<int>>& members_per_unit) = 0;
    virtual void on_unit_changed(const Solution& solution, int unit,
                                 const std::vector<int>& members) = 0;
    // Optional (assignment shape): hear every join and leave directly, inside a batch too, instead
    // of a diff of the whole unit. For aggregates that update in O(1).
    virtual bool supports_member_change() const { return false; }
    virtual void on_member_changed(const Solution& solution, int unit,
                                   const std::vector<int>& members, int /*entity*/,
                                   bool /*joined*/) {
        on_unit_changed(solution, unit, members);
    }
    // With supports_member_change(): an entity that moves between two units comes as this one call,
    // after both units' members and the shared contexts are updated. The default calls the leave,
    // then the join; override it when one pass can do both.
    virtual void on_member_moved(const Solution& solution, int entity, int from_unit,
                                 const std::vector<int>& from_members, int to_unit,
                                 const std::vector<int>& to_members) {
        on_member_changed(solution, from_unit, from_members, entity, /*joined=*/false);
        on_member_changed(solution, to_unit, to_members, entity, /*joined=*/true);
    }
    virtual double cost() const = 0;

    // Optional (assignment shape): the raw cost with `entity` in `to_unit` instead of `from_unit`
    // (either may be -1, not both, and they differ), before the change: exactly what cost() would
    // return after it. Nothing may change but scratch. Sampled at reset. The objective prices
    // changes without applying them only when every constraint with a weight supports it.
    virtual bool supports_change_preview() const { return false; }
    virtual double change_preview_cost(const Solution& /*solution*/, int /*entity*/,
                                       int /*from_unit*/, int /*to_unit*/) const {
        return cost();
    }

    // The same for a batch: the raw cost once every one of `moves` is made. Every entity is there
    // once, with from_unit != to_unit.
    virtual bool supports_batch_preview() const { return false; }
    virtual double batch_preview_cost(const Solution& /*solution*/, const EntityMove* /*moves*/,
                                      int /*count*/) const {
        return cost();
    }

    // Optional: where the raw cost is kept, for a global whose raw cost is an integer that
    // something keeps current (a shared context's tally, say): an address and a sign of 1 or -1 (a
    // reward), so that cost() == sign * *value at every score. The score then reads the value
    // instead of calling cost(). The address must stay valid as long as the global belongs to the
    // objective. Not for a raw cost computed when asked.
    //
    // `previewed`, optional: the address where the context's preview_moves() leaves what `value`
    // will hold after the moves. When every global has a source and an unshaped whole weight below
    // 2^20, a preview is one call and one integer sum.
    struct RawSource {
        const std::int64_t* value = nullptr;
        std::int64_t sign = 1;
        const std::int64_t* previewed = nullptr;
    };
    virtual RawSource raw_source() const { return {}; }

    // Optional: true when nothing but this global's own cost() reads what it keeps, and reset()
    // rebuilds all of it. At weight 0 the objective then sends it no change, and resets it before
    // constraint_costs() reports its raw cost. That reset can come at any point between two changes
    // and must not affect anything else, so a global whose reset() changes a shared context other
    // components read must not declare it.
    virtual bool idle_at_weight_zero() const { return false; }

    // Optional: true when everything this global's cost() reads is in its shared context
    // (shared_context_key) and that context hears every change itself (hears_member_changes on an
    // assignment, on_list_changed on a sequence). The objective then notifies only the context,
    // however many globals read it. Refused at reset without such a context.
    virtual bool notified_through_context() const { return false; }

    // Whether the cost can differ between two lists that lists_alike (solution_traits.hpp) calls
    // alike, because it reads something else of a list (its id, a table keyed by it). true is
    // always safe.
    virtual bool tells_alike_lists_apart() const { return true; }

    // Optional (assignment shape): where the constraint is violated and by whom
    // (violation_source.hpp), kept current like the cost, for violation-guided moves. Read only
    // while the constraint is hard with a weight. Must live as long as the constraint's objective.
    virtual const ViolationSource* violation_source() const { return nullptr; }

    // As UnitConstraint::raw_cost_can_be_negative, for the single total.
    virtual bool raw_cost_can_be_negative(const Solution& /*solution*/) const { return false; }

    // Optional (sequence shape): what cost() would be if each `changes[i].unit` held
    // `*changes[i].members` (at most two units for the built-in moves), without changing anything.
    // One global that does not support it switches previews off for the whole objective.
    virtual bool supports_preview() const { return false; }
    virtual double preview_cost(const Solution& /*solution*/, const PreviewedUnit* /*changes*/,
                                int /*count*/) const {
        return cost();
    }
    // Optional: true when, on the solution reset() was given, cost() is 0 and stays 0 whatever the
    // units hold (a rule over groups on a plan without groups). Sampled after reset(); a preview
    // then skips the constraint.
    virtual bool costs_nothing() const { return false; }
    // Sequence shape, optional: a cost that is a sum over the units,
    //   cost() == constant + preview_part_factor() * (sum of every unit's part),
    // where a unit's part is a term of the shared context (preview_part_term(), -1 = not such a
    // cost) and preview_unit_parts() holds every unit's current part. A preview then gets the parts
    // from SharedConstraintContext::preview_unit and does not ask this constraint. Sampled after
    // reset().
    virtual int preview_part_term() const { return -1; }
    virtual double preview_part_factor() const { return 1.0; }
    virtual const std::int64_t* preview_unit_parts() const { return nullptr; }
    // The piecewise form (see UnitConstraint::piecewise_cost): read `changes[i].pieces` instead of
    // `*changes[i].members`, which may be null. Return false to fall back to preview_cost() for
    // this call.
    virtual bool supports_piecewise_preview() const { return false; }
    virtual bool piecewise_preview_cost(const Solution& /*solution*/,
                                        const PreviewedUnit* /*changes*/, int /*count*/,
                                        double& /*out*/) const {
        return false;
    }

    // Optional: constraints returning the same key share one context, owned by the objective.
    // Typically for a projection that several globals read.
    virtual const char* shared_context_key() const { return nullptr; }
    virtual std::unique_ptr<SharedConstraintContext> create_shared_context() const {
        return nullptr;
    }
    virtual void bind_shared_context(SharedConstraintContext& /*context*/) {}
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_GLOBAL_CONSTRAINT_HPP
