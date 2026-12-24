// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_CUSTOM_BATCH_MOVE_HPP
#define OPTIMARU_MOVE_CUSTOM_BATCH_MOVE_HPP

#include <random>
#include <string>
#include <vector>

#include "optimaru/move/custom/operators.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/solution/preview_evaluation.hpp"
#include "optimaru/solution/solution_traits.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// BatchMove (assignment shape)
// ---------------------------------------------------------------------------
// A custom move that is a list of entities and the values they get: close a
// facility, empty a bin, swap two blocks. The subclass only says which, in
// propose(); scoring, writing and undoing are done here. While every
// constraint can price a batch before it is made
// (Objective::previews_batches), a rejected move never touches the solution;
// otherwise it is written in one batch, scored and undone.
//
// A move that looks at several candidates and makes the best of them says how
// many in candidates(): propose() is then called once per candidate.
//
//     class CloseFacilityMove final : public optimaru::BatchMove<Problem> {
//         const char* name() const override { return "closeFacility"; }
//         bool propose(const Problem& problem, std::mt19937_64& rng,
//                      std::vector<optimaru::EntityChange>& changes) override;
//     };
//
// Its counterpart for lists is ListBatchMove (move/custom/list_batch_move.hpp).
template <typename Solution>
class BatchMove : public MoveOperator<Solution> {
    static_assert(SolutionTraits<Solution>::shape == Shape::Assignment,
                  "BatchMove is a move for assignment solutions: ListBatchMove is the one for "
                  "lists");

public:
    // One random move: append the entities and their new values to `changes`
    // (empty on entry), each entity at most once and none that is pinned. An
    // entity may be given the value it already holds, and one without a value
    // stands for -1: no more of them than before, unless may_unassign(). False,
    // or no change at all, when no move is possible.
    virtual bool propose(const Solution& solution, std::mt19937_64& rng,
                         std::vector<EntityChange>& changes) = 0;
    // Called at the start of every step, before propose(): how many candidates
    // the step draws, of which the best scored is the move. What they share
    // (a seed entity, say) is drawn here. 0 = no move this step. Default: one.
    virtual int candidates(const Solution& /*solution*/, std::mt19937_64& /*rng*/) { return 1; }

    bool apply(OperatorContext<Solution>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) final {
        const int candidate_count = candidates(ctx.editor.solution(), rng);
        bool found = false;
        for (int i = 0; i < candidate_count; ++i) {
            // The best so far, when it was written, is taken back first: every
            // candidate starts from the same solution.
            if (found && !previewed_) undo_last(ctx);
            candidate_.clear();
            const bool drawn =
                    propose(ctx.editor.solution(), rng, candidate_) && !candidate_.empty();
            if (drawn) {
                if (checks_proposals(ctx.editor)) require_contract(ctx.editor.solution());
                bool applied = false;
                const Score score =
                        score_batch(ctx.editor, candidate_.data(),
                                    static_cast<int>(candidate_.size()), &applied, &tried_before_);
                if (!found || score > score_) {
                    found = true;
                    score_ = score;
                    previewed_ = !applied;
                    changes_.swap(candidate_);
                    before_.swap(tried_before_);
                    continue;
                }
                if (applied)
                    assign_batch(ctx.editor, tried_before_.data(),
                                 static_cast<int>(tried_before_.size()));
            }
            if (found && !previewed_) apply_previewed(ctx);
        }
        if (!found) return false;
        for (const EntityChange& change : changes_) entities.push_back(change.entity);
        return true;
    }
    void undo_last(OperatorContext<Solution>& ctx) final {
        assign_batch(ctx.editor, before_.data(), count());
    }
    bool previewed(Score& score) const final {
        if (previewed_) score = score_;
        return previewed_;
    }
    void apply_previewed(OperatorContext<Solution>& ctx) final {
        assign_batch(ctx.editor, changes_.data(), count());
    }

private:
    int count() const { return static_cast<int>(changes_.size()); }
    // checks_proposals(): what propose() promises of the changes it lists.
    void require_contract(const Solution& solution) {
        using Traits = SolutionTraits<Solution>;
        const int entities = Traits::entity_count(solution);
        const int values = Traits::value_count(solution);
        int placed = 0;     // how many more have a value than before
        int left_out = -1;  // one that had a value and gets none
        listed_.clear();
        for (const EntityChange& change : candidate_) {
            const int e = change.entity;
            if (e < 0 || e >= entities) {
                broken(no_such("entity", e, entities));
            }
            if (change.value < -1 || change.value >= values) {
                broken(no_such("value", change.value, values) + " for entity " + std::to_string(e));
            }
            if (entity_is_pinned<Traits>(solution, e)) {
                broken("the pinned entity " + std::to_string(e));
            }
            const bool had_value = Traits::value_of(solution, e) >= 0;
            placed += (change.value >= 0) - had_value;
            if (had_value && change.value < 0) left_out = e;
            listed_.push_back(e);
        }
        const int twice = sort_and_find_twice(listed_);
        if (twice >= 0) broken("entity " + std::to_string(twice) + " twice");
        if (placed < 0 && !this->may_unassign()) {
            broken("to leave " + left_entity_out(left_out));
        }
    }
    [[noreturn]] void broken(const std::string& what) const {
        broken_contract(this->name(), "proposed " + what);
    }

    std::vector<EntityChange> candidate_;
    std::vector<EntityChange> tried_before_;
    std::vector<EntityChange> changes_;
    // What undo_last() writes back. Out of date while previewed_: a previewed
    // move was not written, so nothing takes it back.
    std::vector<EntityChange> before_;
    std::vector<int> listed_;  // require_contract() only
    Score score_;
    bool previewed_ = false;
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_CUSTOM_BATCH_MOVE_HPP
