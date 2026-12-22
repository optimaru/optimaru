// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_SMALL_MOVE_MIX_HPP
#define OPTIMARU_MOVE_SMALL_MOVE_MIX_HPP

#include <array>
#include <random>
#include <utility>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/move/small/change.hpp"
#include "optimaru/move/small/cross_exchange.hpp"
#include "optimaru/move/small/element_swap.hpp"
#include "optimaru/move/small/list_move.hpp"
#include "optimaru/move/small/movable_entity.hpp"
#include "optimaru/move/small/move_draw.hpp"
#include "optimaru/move/small/or_opt.hpp"
#include "optimaru/solution/preview_evaluation.hpp"
#include "optimaru/move/small/relocate.hpp"
#include "optimaru/move/small/swap.hpp"
#include "optimaru/move/small/two_opt.hpp"
#include "optimaru/move/small/two_opt_star.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// MoveMixSampler
// ---------------------------------------------------------------------------
// The ordinary moves of a solve, one random draw at a time, each in a file of
// its own:
//   assignment shape: change.hpp (give one entity another value) and swap.hpp
//                     (two entities exchange values);
//   sequence shape:   relocate.hpp (move one element), element_swap.hpp,
//                     two_opt.hpp (reverse a segment within one list),
//                     or_opt.hpp (move a 2-3 element segment), two_opt_star.hpp
//                     (tail swap) and cross_exchange.hpp; mixed by MoveMix
//                     weights (the last three default to 0).
// Moves follow a do/undo protocol: sample() scores one (previewed, or applied
// through the Editor), and the caller keeps it (apply_previewed) or rejects it
// (undo). The solver's step loop and the stagnation kick's polish both take
// their candidates from here.
//
// A new move of the mix is a file here with its draw, a weight in MoveMix and
// a branch in draw_assignment_move or draw_list_move below; a move that needs
// more than one draw at a time is a MoveOperator instead (operators.hpp).
template <typename Solution>
class MoveMixSampler {
    using Traits = SolutionTraits<Solution>;

public:
    // `index` is the solve's element index (sequence shape), which every
    // applied move keeps in sync.
    MoveMixSampler(const Settings& config, const Neighborhoods& nearby,
                   ElementIndex<Solution>& index)
        : draw_{config, nearby, index} {}

    // Draw one move of the mix and score it. Returns true
    // when the move is NOT applied on return: its preview was served and
    // `score` is that preview, so the caller applies it (apply_previewed) only
    // if it keeps it. Returns false when the move IS applied on return and
    // `score` is the applied score; the caller undoes a rejection (undo).
    //
    // A change of one entity (score_change), a swap of two entities' values
    // (score_batch) and a sequence move (evaluate_with_preview with a no-op
    // undo) are applied when the objective declines the preview, or when
    // ScoreChecks::Full applies them to check the preview against the applied
    // score (ScoreMismatchError on a mismatch).
    //
    // `kind` is the small move to draw (kinds(); the step's move table,
    // move/move_table.hpp, draws it), or -1 to draw one by MoveMix weights
    // (the kick's polish, and a step a use case's move handed over). A kind
    // that does not apply to what was drawn (a 2-opt in a list of one) falls
    // back as a weight of 0 does: to relocate, or to change.
    bool sample(Editor<Solution>& editor, std::mt19937_64& rng, SampledMove& move, Score& score,
                int kind = -1) {
        if constexpr (Traits::shape == Shape::Assignment) {
            move = draw_assignment_move(editor.solution(), rng, kind);
            if (move.entity_count == 1) {  // a change, not applied yet
                bool applied = false;
                score = score_change(editor, move.entities[0], move.value, &applied);
                return !applied;
            }
            const auto changes = swap_changes(move);
            bool applied = false;
            score = score_batch(editor, changes.data(), 2, &applied);
            return !applied;
        } else {
            move = draw_list_move(editor.solution(), rng, kind);
            bool applied = false;
            score = evaluate_with_preview(
                    editor,
                    [&](Objective<Solution>& objective, Score& out) {
                        return ListMoves<Solution>::preview(objective, move.list, out);
                    },
                    [&] { ListMoves<Solution>::apply(editor, draw_.index, move.list); }, [] {},
                    /*served=*/nullptr, &applied);
            return !applied;  // the no-op undo left an applied move in place
        }
    }

    // The small moves of this shape and their MoveMix weights, in the order
    // of the kinds sample() takes: each is an entry of the step's move table.
    // A move this solution can never make (a swap with one entity, a move
    // between lists with one list) has no weight here, so it gets no share.
    static std::vector<std::pair<const char*, double>> kinds(const MoveMix& ms,
                                                             const Solution& solution) {
        if constexpr (Traits::shape == Shape::Assignment) {
            const bool pair = Traits::entity_count(solution) >= 2;
            return {{"change", ms.change_weight}, {"swap", pair ? ms.swap_weight : 0.0}};
        } else {
            const bool lists = Traits::list_count(solution) >= 2;
            const bool run = Traits::element_count(solution) >= 3;
            return {{"relocate", ms.relocate_weight},
                    {"elementSwap", ms.list_swap_weight},
                    {"twoOpt", ms.two_opt_weight},
                    {"orOpt", run ? ms.or_opt_weight : 0.0},
                    {"twoOptStar", lists ? ms.tail_swap_weight : 0.0},
                    {"crossExchange", lists ? ms.cross_exchange_weight : 0.0}};
        }
    }

    // Apply a move sample() only previewed.
    void apply_previewed(Editor<Solution>& editor, const SampledMove& move) {
        if constexpr (Traits::shape == Shape::Sequence) {
            ListMoves<Solution>::apply(editor, draw_.index, move.list);
        } else {
            if (move.entity_count == 1) {
                editor.assign(move.entities[0], move.value);
            } else {
                assign_batch(editor, swap_changes(move).data(), 2);
            }
        }
    }

    // Revert a move sample() left applied.
    void undo(Editor<Solution>& editor, const SampledMove& move) {
        if constexpr (Traits::shape == Shape::Assignment) {
            if (move.entity_count == 1) {  // change
                editor.assign(move.entities[0], move.previous[0]);
            } else {  // swap
                editor.begin_batch();
                editor.assign(move.entities[0], move.previous[0]);
                editor.assign(move.entities[1], move.previous[1]);
                editor.end_batch();
            }
        } else {
            ListMoves<Solution>::undo(editor, draw_.index, move.list);
        }
    }

private:
    MoveDraw<Solution> draw_;

    // A drawn swap: each of the two entities gets the value the other holds.
    static std::array<EntityChange, 2> swap_changes(const SampledMove& move) {
        return {{{move.entities[0], move.previous[1]}, {move.entities[1], move.previous[0]}}};
    }

    // Pick a movable entity, then draw a change or a swap by MoveMix weights,
    // without touching the solution.
    SampledMove draw_assignment_move(const Solution& solution, std::mt19937_64& rng, int kind) {
        const SelectionSettings& select = draw_.config.selection;
        const MoveMix& ms = draw_.config.moves;
        const int entity_count = Traits::entity_count(solution);

        int e = select.entity_hint ? select.entity_hint(rng) : -1;
        if (e < 0) e = random_index(rng, entity_count);
        e = movable_entity(solution, e, rng);  // never move a pinned entity

        const double change_weight = kind < 0 ? ms.change_weight : kind == 0 ? 1.0 : 0.0;
        const double swap_weight = entity_count < 2 ? 0.0
                                   : kind < 0       ? ms.swap_weight
                                   : kind == 1      ? 1.0
                                                    : 0.0;
        const double total = change_weight + swap_weight;

        SampledMove move;
        move.entities[0] = e;
        move.previous[0] = Traits::value_of(solution, e);
        // A given kind needs no draw.
        if (kind >= 0 ? swap_weight <= 0.0
                      : (random_unit(rng) * total < change_weight || total <= 0)) {
            draw_change(solution, draw_, rng, move);
        } else {
            draw_swap(solution, draw_, rng, move);
        }
        return move;
    }

    // Pick an element, then one of the applicable sequence moves by MoveMix
    // weights, without touching the solution. During the search every element
    // is assigned, so the element index gives a uniformly random (list,
    // position) in O(1).
    SampledMove draw_list_move(const Solution& solution, std::mt19937_64& rng, int kind) {
        const MoveMix& ms = draw_.config.moves;
        const int list_count = Traits::list_count(solution);
        const int element_count = Traits::element_count(solution);

        const int e1 = random_index(rng, element_count);
        const int size1 = Traits::list_size(solution, draw_.index.list_of(e1));

        // Union move selector: weighted pick among the applicable moves.
        const auto weight = [kind](int k, double configured) {
            return kind < 0 ? configured : kind == k ? 1.0 : 0.0;
        };
        const double w_relocate = weight(0, ms.relocate_weight);
        const double w_swap = weight(1, ms.list_swap_weight);
        const double w_two_opt = size1 < 2 ? 0.0 : weight(2, ms.two_opt_weight);
        const double w_or_opt = element_count < 3 ? 0.0 : weight(3, ms.or_opt_weight);
        const double w_tail_swap = list_count < 2 ? 0.0 : weight(4, ms.tail_swap_weight);
        const double w_inter_exchange = list_count < 2 ? 0.0 : weight(5, ms.cross_exchange_weight);
        const double total =
                w_relocate + w_swap + w_two_opt + w_or_opt + w_tail_swap + w_inter_exchange;

        // A given kind needs no draw: its weight is the only one.
        const double dice = kind < 0 ? random_unit(rng) * total : 0.0;
        if (dice < w_relocate || element_count < 2 || total <= 0) {
            return sample_relocate(solution, draw_, rng, e1);
        }
        if (dice < w_relocate + w_swap) return sample_element_swap(solution, draw_, rng, e1);
        if (dice < w_relocate + w_swap + w_two_opt) return sample_two_opt(solution, draw_, rng, e1);
        if (dice < w_relocate + w_swap + w_two_opt + w_or_opt) {
            return sample_or_opt(solution, draw_, rng, e1);
        }
        if (dice < w_relocate + w_swap + w_two_opt + w_or_opt + w_tail_swap) {
            return sample_two_opt_star(solution, draw_, rng, e1);
        }
        return sample_cross_exchange(solution, draw_, rng, e1);
    }
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_SMALL_MOVE_MIX_HPP
