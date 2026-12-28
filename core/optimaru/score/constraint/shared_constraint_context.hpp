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

// State that several constraints of one objective share. The generation advances once per
// rebuild(), so that a common projection is rebuilt once.
struct SharedConstraintContext {
    virtual ~SharedConstraintContext() = default;
    std::uint64_t generation = 0;
    void begin_reset() { ++generation; }

    // Sequence shape: called once per list at reset, and after a list has changed, before the
    // constraints re-cost it. The place for a per-list projection such as prefix sums. Read the
    // lists from the solution a constraint handed over in on_reset(). Every rejected compound move
    // resets, so mark the list here and rebuild it on the first read.
    virtual void on_list_changed(int /*list*/) {}

    // Assignment shape, optional: true to hear every join and leave once (on_member_changed),
    // before the constraints do. That includes the inverse writes of a rolled-back move, so what is
    // folded must be exactly reversible. Sampled at reset.
    virtual bool hears_member_changes() const { return false; }
    virtual void on_member_changed(int /*unit*/, int /*entity*/, bool /*joined*/) {}

    // Non-zero and different for every move preview, 0 outside one. A unit has one candidate per
    // preview, so what a context works out for it may be kept under this number and reused by every
    // component. Outside a preview nothing kept may be reused.
    std::uint64_t preview_pass = 0;

    // Assignment shape, optional: works out what every RawSource::previewed value will be after
    // `moves` (each entity once). Called once per preview in place of the globals' own previews.
    // Only scratch may change. Required of a context whose globals name a previewed value.
    virtual void preview_moves(const EntityMove* /*moves*/, int /*count*/) {}

    // Sequence shape, optional: prices a candidate unit for several components in one call. A unit
    // constraint names a term (UnitConstraint::preview_term), its raw cost on a unit, which must be
    // a whole number and the same as its piecewise_cost(). At every reset the objective binds the
    // terms of each unit (bind_preview_terms); in a preview it asks once per candidate unit
    // (preview_unit).
    //
    // A term has one of three uses:
    //   Hard  hard_weight * raw is added to UnitPreview::hard. Decline the call (return false) when
    //         |raw| > limit, where the product would no longer be exact.
    //   Soft  soft_weight * raw is added to UnitPreview::soft_total, in any order.
    //   Raw   the raw cost goes to UnitPreview::raw, at the term's place among the unit's Raw
    //         terms; the objective shapes it itself, or reads it as a global's part
    //         (preview_part_term).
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
    // The terms of `unit` until the next reset, in the order their answers are read. False (the
    // default): the context does not serve this unit, and the components are asked themselves.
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
