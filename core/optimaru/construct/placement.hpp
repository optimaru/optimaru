// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_CONSTRUCT_PLACEMENT_HPP
#define OPTIMARU_CONSTRUCT_PLACEMENT_HPP

#include "optimaru/score/score.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/preview_evaluation.hpp"
#include "optimaru/solution/solution_traits.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// Placing one element at its best place, by a full scan
// ---------------------------------------------------------------------------
// What building a solution and rebuilding a ruined part share: construction
// (construct/) places every unplaced element this way, and the repair
// (repair.hpp) falls back to it where it has no faster candidate list.

// Assign entity e the value with the best score (the first on ties). Construction
// (first_fit) and the repair (repair.hpp) both use it.
template <typename Solution>
void place_best_value(Editor<Solution>& editor, int e, int value_count) {
    Score best_score;
    bool best_initialized = false;
    int best_value = 0;
    for (int v = 0; v < value_count; ++v) {
        const Score candidate = score_change(editor, e, v);
        if (!best_initialized || candidate > best_score) {
            best_score = candidate;
            best_initialized = true;
            best_value = v;
        }
    }
    editor.assign(e, best_value);
}

// Insert element e at the best position over all (list, position) pairs (the
// first on ties). Does not touch the local search's element index.
template <typename Solution>
void place_cheapest_insertion_full_scan(Editor<Solution>& editor, int e) {
    using Traits = SolutionTraits<Solution>;
    Solution& solution = editor.solution();
    const int list_count = Traits::list_count(solution);
    Score best_score;
    bool best_initialized = false;
    int best_list = 0, best_pos = 0;
    for (int l = 0; l < list_count; ++l) {
        const int size = Traits::list_size(solution, l);
        for (int p = 0; p <= size; ++p) {
            editor.insert(l, p, e);
            Score candidate = editor.score();
            editor.remove(l, p);
            if (!best_initialized || candidate > best_score) {
                best_score = candidate;
                best_initialized = true;
                best_list = l;
                best_pos = p;
            }
        }
    }
    editor.insert(best_list, best_pos, e);
}

}  // namespace optimaru

#endif  // OPTIMARU_CONSTRUCT_PLACEMENT_HPP
