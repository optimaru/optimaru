// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_CUSTOM_BATCH_MOVE_HPP
#define OPTIMARU_MOVE_CUSTOM_BATCH_MOVE_HPP

#include <cassert>
#include <cstddef>
#include <random>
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
//     class CloseFacilityMove final : public optimaru::BatchMove<Problem> {
//         const char* name() const override { return "closeFacility"; }
//         bool propose(const Problem& problem, std::mt19937_64& rng,
//                      std::vector<optimaru::EntityChange>& changes) override;
//     };
template <typename Solution>
class BatchMove : public MoveOperator<Solution> {
    static_assert(SolutionTraits<Solution>::shape == Shape::Assignment,
                  "BatchMove is a move for assignment solutions");

public:
    // One random move: append the entities and their new values to `changes`
    // (empty on entry), each entity at most once and none that is pinned. An
    // entity may be given the value it already holds. False, or no change at
    // all, when no move is possible.
    virtual bool propose(const Solution& solution, std::mt19937_64& rng,
                         std::vector<EntityChange>& changes) = 0;

    bool apply(OperatorContext<Solution>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) final {
        changes_.clear();
        if (!propose(ctx.editor.solution(), rng, changes_) || changes_.empty()) return false;
        for (const EntityChange& change : changes_) entities.push_back(change.entity);
        assert(keeps_the_contract(ctx.editor.solution()));
        bool applied = false;
        score_ = score_batch(ctx.editor, changes_.data(), count(), &applied, &before_);
        previewed_ = !applied;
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
    // Each entity once, none pinned (a debug build's check).
    bool keeps_the_contract(const Solution& solution) const {
        for (std::size_t i = 0; i < changes_.size(); ++i) {
            if (entity_is_pinned<SolutionTraits<Solution>>(solution, changes_[i].entity))
                return false;
            for (std::size_t j = 0; j < i; ++j)
                if (changes_[j].entity == changes_[i].entity) return false;
        }
        return true;
    }

    std::vector<EntityChange> changes_;
    std::vector<EntityChange> before_;  // what undo_last() writes, when the move was written
    Score score_;
    bool previewed_ = false;
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_CUSTOM_BATCH_MOVE_HPP
