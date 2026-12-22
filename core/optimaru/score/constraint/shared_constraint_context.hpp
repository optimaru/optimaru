// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_SHARED_CONSTRAINT_CONTEXT_HPP
#define OPTIMARU_SCORE_CONSTRAINT_SHARED_CONSTRAINT_CONTEXT_HPP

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
#include "optimaru/score/constraint/preview_pieces.hpp"

namespace optimaru {

struct EntityMove;  // global_constraint.hpp

// Objective-owned, type-erased state shared by related constraints. The
// objective advances the generation once per rebuild(), letting
// a domain rebuild a common projection exactly once without process-global or
// thread-local caches.
struct SharedConstraintContext {
    virtual ~SharedConstraintContext() = default;
    std::uint64_t generation = 0;
    void begin_reset() { ++generation; }

    // sequence shape: called by the objective once per shared context when a list
    // has changed (after the change, before the constraints re-cost it) and
    // once per list at reset, after every constraint's on_reset()/reset(). The
    // place for a per-list projection several components read, such as the
    // prefix sums behind a piecewise preview (see UnitConstraint::
    // piecewise_cost): one notification per change however many components
    // share it. The context reads the lists from the solution a constraint
    // handed it in on_reset(). A reset follows every rejected compound move
    // (Snapshot::restore), so a context that rebuilds eagerly here
    // pays a full rebuild per reset; marking the list and rebuilding on the
    // first read is the cheaper design (see the VRP RouteSumsContext).
    virtual void on_list_changed(int /*list*/) {}

    // assignment shape, optional: the same for one join or leave. A context
    // that answers true here (sampled at reset) hears every one of them once,
    // through on_member_changed, before the unit constraints and the globals
    // do: inside a batch too, and the inverse writes of a rolled-back move,
    // so an aggregate it folds from them must be exactly reversible. The
    // place for a projection several components read (per-owner busy masks,
    // say), kept up once per change however many components share it. Like
    // on_list_changed, it reads the solution a constraint handed it in its
    // reset.
    virtual bool hears_member_changes() const { return false; }
    virtual void on_member_changed(int /*unit*/, int /*entity*/, bool /*joined*/) {}

    // Non-zero while the objective prices one move preview (every candidate
    // unit's piecewise_cost(), then every global's piecewise_preview_cost(); on
    // the assignment shape the deltas of the units, then every global's
    // change_preview_cost() or batch_preview_cost()), and a different number
    // for every preview; 0 outside one. A unit has one
    // candidate per preview, so what a context works out for a candidate unit
    // (a walk over its pieces, say) may be kept under this number and handed
    // to every component that asks about the same unit in the same preview,
    // whatever their order. Outside a preview (cost(), a direct
    // piecewise_cost() call) nothing kept may be reused.
    std::uint64_t preview_pass = 0;

    // assignment shape, optional: works out, before `moves` are made, what
    // every value a global names as its RawSource::previewed will be after
    // them. Called once per preview, in place of those globals' own previews,
    // with the moves batch_preview_cost() takes (each entity once). Only
    // scratch may change. A context whose globals name a previewed value must
    // override it: nothing else writes those values.
    virtual void preview_moves(const EntityMove* /*moves*/, int /*count*/) {}

    // sequence shape, optional: prices a candidate unit for several of this
    // context's components in one call. A unit constraint that reads this
    // context may name a term (UnitConstraint::preview_term): its raw cost on
    // a unit, a whole number (a count, seconds, a load; a component whose raw
    // cost may be fractional names none). At every reset the objective tells
    // the context which terms a preview will ask of each unit and how each
    // enters the score (bind_preview_terms); in a preview it then asks once
    // per candidate unit (preview_unit) instead of once per component
    // (piecewise_cost, which must share the term's definition).
    //
    // A term is bound in one of three uses:
    //   Hard  hard_weight * raw is added to UnitPreview::hard. The context
    //         declines the call (returns false) when |raw| > limit: the
    //         product would then leave the range the objective rounds
    //         exactly.
    //   Soft  soft_weight * raw is added to UnitPreview::soft_total (in any
    //         order: the objective needs the total within the soft
    //         tolerance, not bit for bit).
    //   Raw   the raw cost goes to UnitPreview::raw, at the term's place
    //         among the unit's Raw terms: the objective shapes it itself
    //         (an exponent, an offset, a level that rounds), or reads it as a
    //         global's part (GlobalConstraint::preview_part_term).
    // Hard and Soft are the unshaped contributions, weight times raw cost, so
    // the context can add a unit up in one straight pass with its own
    // integers; the weights stay the components' own, sampled at reset.
    enum class TermUse : std::uint8_t { Raw, Hard, Soft };
    struct PreviewTerm {
        int term = -1;
        TermUse use = TermUse::Raw;
        std::int64_t hard_weight = 0;
        std::int64_t limit = 0;
        double soft_weight = 0.0;
    };
    static constexpr int kMaxPreviewTerms = 16;
    struct UnitPreview {
        std::int64_t hard;
        double soft_total;
        std::int64_t raw[kMaxPreviewTerms];
    };
    // The terms of `unit` until the next reset, in the order their answers
    // are read. False: the context does not serve this unit (the default);
    // the objective asks the components themselves.
    virtual bool bind_preview_terms(int /*unit*/, const PreviewTerm* /*terms*/, int /*count*/) {
        return false;
    }
    // The bound terms of `unit` holding `pieces`. False declines this call.
    virtual bool preview_unit(int /*unit*/, const ListPiece* /*pieces*/, int /*count*/,
                              UnitPreview& /*out*/) {
        return false;
    }
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_SHARED_CONSTRAINT_CONTEXT_HPP
