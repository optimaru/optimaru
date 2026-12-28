// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CALCULATION_OBJECTIVE_HPP
#define OPTIMARU_SCORE_CALCULATION_OBJECTIVE_HPP

#include "optimaru/score/score.hpp"

namespace optimaru {

// One entity and the value it gets (assignment shape; -1 = none).
struct EntityChange {
    int entity;
    int value;
};

// The use case's scoring. The engine reports every change of a decision variable, so the score is
// kept up to date in O(change) instead of O(solution).
//
// Call sequence (driven by the Editor):
//   1. rebuild(solution)        before solving, and whenever a clean slate is needed
//   2a. assignment shape:
//       before_assign(entity)   the entity still has its OLD value: take its contribution out
//       after_assign(entity)    the entity has its NEW value: add it back
//   2b. sequence shape:
//       before_list_edit(list)  the list still has its OLD contents
//       after_list_edit(list)   the list has its NEW contents
//   3. score()                  cheap: read from the maintained state
//
// Override the pair that matches your solution's Shape. What is unassigned (value -1, or an element
// in no list) must contribute nothing: construction scores partial solutions. After any sequence of
// hooks, score() must equal a full recompute (checked under ScoreChecks::Full).
template <typename Solution>
class Objective {
public:
    virtual ~Objective() = default;

    virtual void rebuild(Solution& solution) = 0;
    virtual Score score() = 0;

    // For the checks only: the summed magnitudes of the contributions in Score::soft as of the last
    // rebuild(), which bound the rounding of a sum in another order (scores_agree). 0 = nothing
    // rounds, as with whole numbers.
    virtual double soft_magnitude() const { return 0.0; }

    // assignment-variable hooks.
    virtual void before_assign(int /*entity_index*/) {}
    virtual void after_assign(int /*entity_index*/) {}

    // Optional, for moves that change several entities: the per-entity hooks are still called, but
    // expensive derived state may wait until the outermost batch ends. No score is read inside one.
    virtual void begin_batch() {}
    virtual void end_batch() {}

    // Optional: save only the touched derived state, and restore it after the engine wrote back the
    // variables of a rejected move. No score is read between begin_rollback() and end_trial().
    virtual void begin_trial() {}
    virtual void begin_rollback() {}
    virtual void end_trial(bool /*accepted*/) {}

    // sequence-variable hooks.
    virtual void before_list_edit(int /*list_index*/) {}
    virtual void after_list_edit(int /*list_index*/) {}

    // Assignment shape, optional: the score with `entity_index` holding `value`, without touching
    // the solution or the objective's state. Return true and fill `out` when it is exact; false has
    // the engine assign, score and undo instead. Most candidates are rejected, so a preview saves
    // much work. Verified under ScoreChecks::Full. Asked only while previews_changes().
    bool previews_changes() const { return previews_changes_; }
    virtual bool preview_change(int /*entity_index*/, int /*value*/, Score& /*out*/) {
        return false;
    }

    // The same for several entities changed together. Each entity is listed at most once; one that
    // already holds its value changes nothing. Asked only while previews_batches().
    bool previews_batches() const { return previews_batches_; }
    virtual bool preview_batch(const EntityChange* /*changes*/, int /*count*/, Score& /*out*/) {
        return false;
    }

    // Sequence shape, optional: whether the preview hooks below answer for the current solution.
    // Asked once per draw by strategies that only pay off with previews. An objective that answers
    // true implements all six kinds; it may still decline a single move.
    virtual bool has_previews() const { return false; }

    // Whether two lists that lists_alike (solution_traits.hpp) calls alike score any content the
    // same, so that only one empty list of each kind need be tried. False is always safe.
    virtual bool alike_lists_score_alike() const { return false; }
    // Score the solution as if the move were made, without making it. Return true and fill `out`
    // when that is exact; false has the engine apply the move and ask score(). Verified under
    // ScoreChecks::Full. Positions are those of the current solution:
    //  - segment move: the `len` elements at [start, start+len) of from_list go, in order, to
    //    `insert_at` of to_list, which indexes to_list AFTER the segment has been removed (it may
    //    be the same list);
    //  - swap: exchange the elements at (l1, p1) and (l2, p2), same or different lists; the same
    //    position twice is a no-op with the current score;
    //  - reverse: reverse [first, last] of one list;
    //  - tail swap: l1 keeps [0, c1) and takes l2's [c2, end), and vice versa;
    //  - exchange: replace l1's [p1, p1+len1) with l2's [p2, p2+len2) and vice versa, l1 != l2,
    //    either length may be 0.
    virtual bool preview_segment_move(int /*from_list*/, int /*start*/, int /*len*/,
                                      int /*to_list*/, int /*insert_at*/, Score& /*out*/) {
        return false;
    }
    virtual bool preview_swap(int /*l1*/, int /*p1*/, int /*l2*/, int /*p2*/, Score& /*out*/) {
        return false;
    }
    virtual bool preview_reverse(int /*list*/, int /*first*/, int /*last*/, Score& /*out*/) {
        return false;
    }
    virtual bool preview_tail_swap(int /*l1*/, int /*c1*/, int /*l2*/, int /*c2*/, Score& /*out*/) {
        return false;
    }
    virtual bool preview_exchange(int /*l1*/, int /*p1*/, int /*len1*/, int /*l2*/, int /*p2*/,
                                  int /*len2*/, Score& /*out*/) {
        return false;
    }
    //  - insert: put `element`, currently in no list (ruined), at (list, pos).
    virtual bool preview_insert(int /*list*/, int /*pos*/, int /*element*/, Score& /*out*/) {
        return false;
    }

protected:
    // Set at rebuild() whether preview_change() is worth asking; it may still decline.
    void set_previews_changes(bool previews) { previews_changes_ = previews; }
    // The same for preview_batch().
    void set_previews_batches(bool previews) { previews_batches_ = previews; }

private:
    bool previews_changes_ = false;
    bool previews_batches_ = false;
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CALCULATION_OBJECTIVE_HPP
