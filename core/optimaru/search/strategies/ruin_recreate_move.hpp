// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SEARCH_STRATEGIES_RUIN_RECREATE_MOVE_HPP
#define OPTIMARU_SEARCH_STRATEGIES_RUIN_RECREATE_MOVE_HPP

#include <algorithm>
#include <cstdint>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/select/scheme.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/insert/repair.hpp"
#include "optimaru/insert/repair_pool.hpp"
#include "optimaru/search/ruin/removal_gain.hpp"
#include "optimaru/search/ruin/count.hpp"
#include "optimaru/solution/snapshot.hpp"
#include "optimaru/search/operators.hpp"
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

// The built-in strategy. The ruin set comes from the same adaptive pool the
// kick draws from, and the outcome is reported back to it, so a ruin operator
// is credited for what it achieves here too and not only for what it achieves
// in a kick. The repair is drawn the same way from the repair pool (the greedy
// one unless the caller added repairs: RepairPool).
template <typename Solution>
class RuinRecreateMove final : public MoveOperator<Solution> {
public:
    RuinRecreateMove(ElementIndex<Solution>& index, RepairPool<Solution>& repairs,
                     const std::vector<RuinOperator<Solution>*>& ruins,
                     OperatorSelectionScheme& ruin_selector, int max_ruin)
        : step_(index, repairs.greedy()),
          repairs_(repairs),
          ruins_(ruins),
          ruin_selector_(ruin_selector),
          max_ruin_(max_ruin) {}

    const char* name() const override { return "ruinRecreateMove"; }

    bool apply(OperatorContext<Solution>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        const int n = ruin_candidate_count(ctx);
        if (n < 2 || ruins_.empty()) return false;

        // Much smaller than a kick's ruin: it has to be cheap enough to run
        // every few steps, and small enough that the acceptor sees a local
        // change rather than a restart.
        const int ruin_count = clamp_ruin_count(1 + random_index(rng, std::max(1, max_ruin_)), n);

        drawn_repair_ = -1;
        drawn_ruin_ = ruin_selector_.select(rng);
        std::vector<int> ruined = ruins_[drawn_ruin_]->select_ruin_set(ctx, ruin_count, rng);
        return step_.run(ctx.editor, std::move(ruined), n, entities,
                         [&](Editor<Solution>& editor, const std::vector<int>& set) {
                             drawn_repair_ = repairs_.select(repairs_.selector(), rng);
                             repairs_.recreate(drawn_repair_, editor, set, rng, ctx.stop_requested);
                         });
    }

    void undo_last(OperatorContext<Solution>& ctx) override { step_.undo(ctx.editor); }

    // Credit the ruin and the repair that were drawn, on the same
    // four-outcome scale the kick uses.
    void outcome(MoveOutcome outcome) override {
        if (drawn_ruin_ >= 0) ruin_selector_.update(drawn_ruin_, outcome);
        RepairPool<Solution>::update(repairs_.selector(), drawn_repair_, outcome);
    }

private:
    RuinRecreateStep<Solution> step_;
    RepairPool<Solution>& repairs_;
    const std::vector<RuinOperator<Solution>*>& ruins_;
    OperatorSelectionScheme& ruin_selector_;
    int max_ruin_;
    int drawn_ruin_ = -1;
    int drawn_repair_ = -1;
};

// One given ruin with one given repair as an ordinary move (registered with
// Solver::add_ruin_recreate_move): every apply ruins with `ruin`, sized by
// `size`, and recreates with `repair`. Neither is in the solve's pools, so
// the built-in ruin and recreate draw exactly as they would without it.
template <typename Solution>
class PairedRuinRecreateMove final : public MoveOperator<Solution> {
public:
    PairedRuinRecreateMove(std::string name, ElementIndex<Solution>& index,
                           GreedyRepair<Solution>& greedy, RuinOperator<Solution>& ruin,
                           RepairOperator<Solution>& repair, RuinSize size)
        : name_(std::move(name)), step_(index, greedy), ruin_(ruin), repair_(repair), size_(size) {}

    const char* name() const override { return name_.c_str(); }

    bool apply(OperatorContext<Solution>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        const int n = ruin_candidate_count(ctx);
        if (n < 2) return false;
        std::vector<int> ruined;
        if (size_.by_mean) {
            ruined = ruin_.select_ruin_set_of_mean(ctx, size_.mean_count, rng);
        } else {
            const int count =
                    clamp_ruin_count(1 + random_index(rng, std::max(1, size_.max_count)), n);
            ruined = ruin_.select_ruin_set(ctx, count, rng);
        }
        return step_.run(ctx.editor, std::move(ruined), n, entities,
                         [&](Editor<Solution>& editor, const std::vector<int>& set) {
                             RepairContext<Solution> repair_ctx{editor, step_.index(), ctx.nearby,
                                                                step_.greedy(), ctx.stop_requested};
                             repair_.recreate(repair_ctx, set, rng);
                         });
    }

    void undo_last(OperatorContext<Solution>& ctx) override { step_.undo(ctx.editor); }

private:
    std::string name_;
    RuinRecreateStep<Solution> step_;
    RuinOperator<Solution>& ruin_;
    RepairOperator<Solution>& repair_;
    RuinSize size_;
};

}  // namespace optimaru

#endif  // OPTIMARU_SEARCH_STRATEGIES_RUIN_RECREATE_MOVE_HPP
