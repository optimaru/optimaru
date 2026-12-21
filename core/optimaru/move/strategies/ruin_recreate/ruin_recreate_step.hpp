// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_RECREATE_STEP_HPP
#define OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_RECREATE_STEP_HPP

#include <algorithm>
#include <cstdint>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/move/strategies/ruin_recreate/recreate/repair.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/count.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/removal_gain.hpp"
#include "optimaru/move/select/scheme.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/snapshot.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// Destroy-and-repair as an ORDINARY move
// ---------------------------------------------------------------------------
// The same ruin-and-recreate local search fires as a stagnation kick, but entered
// as a normal candidate move: a small ruin is applied, repaired, scored, and
// UNDONE if the acceptor rejects it.
//
// Destroy-and-repair is treated as an ordinary candidate, judged by the normal
// acceptance criterion. A stagnation kick is instead rare and unconditional.
//
// Two moves share that part (RuinRecreateStep):
//  - RuinRecreateMove, the built-in strategy: its ruin and its repair are drawn
//    from the solve's adaptive pools, and the outcome is reported back to
//    them;
//  - PairedRuinRecreateMove: one given ruin with one given repair, sized its
//    own way (RuinSize), which a caller registers as one of its moves with
//    Solver::add_ruin_recreate_move. It learns nothing and teaches the pools
//    nothing.
//
// Works for both shapes: on assignment the repair is plain best-value.

// How a paired move sizes its ruin. Build one with up_to() or mean();
// Solver::add_ruin_recreate_move refuses a size below 1.
struct RuinSize {
    // A count drawn uniformly from 1 to `count` (and kept below the number of
    // candidates), as the built-in move draws its own.
    static RuinSize up_to(int count) { return {false, count, 0.0}; }
    // `count` removed on average, spread by the ruin's own rule
    // (RuinOperator::select_ruin_set_of_mean; SisrRuin's is its paper's).
    static RuinSize mean(double count) { return {true, 0, count}; }

    bool by_mean = false;
    int max_count = 1;
    double mean_count = 0.0;
};

// The part both moves share: take the ruined set out, put it back with a
// given recreate, and undo the whole of it when the acceptor says no.
template <typename Solution>
class RuinRecreateStep {
    using Traits = SolutionTraits<Solution>;

public:
    RuinRecreateStep(ElementIndex<Solution>& index, GreedyRepair<Solution>& repair)
        : index_(index), repair_(repair) {}

    // Ruins `ruined` (deduplicated first, out of `n` candidates) and calls
    // recreate(editor, ruined) to put it back. False, with nothing changed,
    // when nothing is left to ruin. On true `entities` holds what was ruined.
    template <typename Recreate>
    bool run(Editor<Solution>& editor, std::vector<int> ruined, int n, std::vector<int>& entities,
             Recreate&& recreate) {
        repair_.dedupe(editor, ruined, n);
        if (ruined.empty()) return false;

        // Snapshot only once the move is known to happen — it is O(n) ints,
        // negligible next to the score evaluations the repair itself performs,
        // but there is no reason to pay it for a move that never starts.
        SolutionSnapshot<Solution>::capture(before_, editor.solution());
        repair_.ruin(editor, ruined);
        recreate(editor, ruined);
        entities = std::move(ruined);
        return true;
    }

    void undo(Editor<Solution>& editor) {
        if constexpr (Traits::shape == Shape::Sequence) {
            // List by list, through the editor's list hooks: a ruin and its
            // recreate touch a few lists, so the objective and the index pay
            // for those and not for the whole solution (a full restore()
            // rebuilds both).
            Solution& solution = editor.solution();
            SolutionSnapshot<Solution>::for_each_changed_list(solution, before_, [&](int l) {
                SolutionSnapshot<Solution>::restore_list(editor, before_, l);
                index_.reindex(solution, l);
            });
        } else {
            SolutionSnapshot<Solution>::restore(editor, before_);
        }
    }

    ElementIndex<Solution>& index() { return index_; }
    GreedyRepair<Solution>& greedy() { return repair_; }

private:
    ElementIndex<Solution>& index_;
    GreedyRepair<Solution>& repair_;
    SolutionSnapshot<Solution> before_;
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_RECREATE_STEP_HPP
