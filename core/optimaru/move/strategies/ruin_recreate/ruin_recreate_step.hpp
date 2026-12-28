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
#include "optimaru/select/scheme.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/snapshot.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// Ruin and recreate as an ordinary move: a small ruin is repaired, scored, and undone if the
// acceptor rejects it. (The stagnation kick is rare and never rejected.) On assignment the repair
// is plain best value.
//
// Two moves share RuinRecreateStep:
//  - RuinRecreateMove, the built-in strategy, draws its ruin and repair from the solve's adaptive
//    pools and reports the outcome to them;
//  - PairedRuinRecreateMove is one given ruin with one given repair and its own size (RuinSize),
//    which a caller registers with Solver::add_ruin_recreate_move. It leaves the pools alone.

// How a paired move sizes its ruin. Solver::add_ruin_recreate_move refuses a size below 1.
struct RuinSize {
    // Uniformly from 1 to `count`, and below the number of candidates.
    static RuinSize up_to(int count) { return {false, count, 0.0}; }
    // `count` on average, spread by the ruin's own rule (RuinOperator::select_ruin_set_of_mean).
    static RuinSize mean(double count) { return {true, 0, count}; }

    bool by_mean = false;
    int max_count = 1;
    double mean_count = 0.0;
};

// Takes the ruined set out, puts it back with a given recreate, and can undo the whole.
template <typename Solution>
class RuinRecreateStep {
    using Traits = SolutionTraits<Solution>;

public:
    RuinRecreateStep(ElementIndex<Solution>& index, GreedyRepair<Solution>& repair)
        : index_(index), repair_(repair) {}

    // Ruins `ruined` (deduplicated first, out of `n` candidates) and calls recreate(editor, ruined)
    // to put it back. False, with nothing changed, when nothing is left to ruin. On true `entities`
    // holds what was ruined.
    template <typename Recreate>
    bool run(Editor<Solution>& editor, std::vector<int> ruined, int n, std::vector<int>& entities,
             Recreate&& recreate) {
        repair_.dedupe(editor, ruined, n);
        if (ruined.empty()) return false;

        SolutionSnapshot<Solution>::capture(before_, editor.solution());
        repair_.ruin(editor, ruined);
        recreate(editor, ruined);
        entities = std::move(ruined);
        return true;
    }

    void undo(Editor<Solution>& editor) {
        if constexpr (Traits::shape == Shape::Sequence) {
            // List by list through the editor's hooks, so that only the touched lists are paid for.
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
