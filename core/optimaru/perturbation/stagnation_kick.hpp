// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_PERTURBATION_STAGNATION_KICK_HPP
#define OPTIMARU_PERTURBATION_STAGNATION_KICK_HPP

#include <algorithm>
#include <cstdint>
#include <random>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/move/small/move_mix.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/removal_gain.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/count.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/pool.hpp"
#include "optimaru/select/scheme.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// StagnationKick — adaptive ruin & recreate (the ALNS iteration)
// ---------------------------------------------------------------------------
// What the solver does when the search has stalled (PerturbationSettings): one
// large ruin drawn from the pool, the greedy / regret-k recreate, and a short
// hill-climbing polish with the move mix. The result becomes the new
// incumbent unconditionally (perturbation-style); outcomes are still
// classified to adapt the ruin-operator weights. When a kick is due is the
// solver's to decide (Solver::run).
template <typename Solution>
class StagnationKick {
public:
    StagnationKick(const PerturbationSettings& lns, RepairPool<Solution>& repairs,
                   RuinPool<Solution>& ruins, MoveMixSampler<Solution>& moves)
        : lns_(lns), repairs_(repairs), repair_(repairs.greedy()), ruins_(ruins), moves_(moves) {}

    // The part of the kicks that the step loop starts from the best solution
    // instead of the current one.
    static constexpr double kFromBest = 0.5;

    // A share of a small problem is one or two entities, too few to leave a
    // local optimum, so a kick can take this many whatever the share says.
    static constexpr int kFewEntities = 6;

    // One kick; returns the score of the solution it leaves in place.
    Score apply(OperatorContext<Solution>& ctx, const Score& current_score, const Score& best_score,
                std::mt19937_64& rng) {
        Editor<Solution>& editor = ctx.editor;
        const int n = ruin_candidate_count(ctx);
        const double largest = std::max(lns_.max_ruin_fraction,
                                        static_cast<double>(kFewEntities) / std::max(n, 1));
        const int ruin_count = kick_ruin_count(
                static_cast<int>(random_real(rng, lns_.min_ruin_fraction, largest) * n), n,
                lns_.max_ruin_count);

        int op = ruins_.selector().select(rng);
        std::vector<int> ruined = ruins_.operators()[op]->select_ruin_set(ctx, ruin_count, rng);
        // Defensive: a ruin set must be duplicate-free (the built-ins are by
        // construction; a custom operator is not required to be) and must not
        // contain a pinned entity. dedupe() is order-preserving, which is
        // load-bearing — see its comment.
        repair_.dedupe(editor, ruined, n);
        repair_.ruin(editor, ruined);
        const int repair = repairs_.select(repairs_.selector(), rng);
        repairs_.recreate(repair, editor, ruined, rng, ctx.stop_requested);

        // Polish the recreated solution with hill-climbing small moves so the
        // outcome classification below reflects the kick's real potential.
        Score candidate = editor.score();
        for (std::int64_t i = 0; i < lns_.polish_steps; ++i) {
            SampledMove move;
            Score polished;
            const bool previewed = moves_.sample(editor, rng, move, polished);
            if (polished >= candidate) {
                if (previewed) moves_.apply_previewed(editor, move);
                candidate = polished;
            } else if (!previewed) {
                moves_.undo(editor, move);
            }
        }
        // The kick is kept whatever it scored; the outcome only adapts the
        // ruin weights ("accepted" = it held the current score).
        const MoveOutcome outcome =
                classify_outcome(candidate, current_score, best_score, candidate == current_score);
        ruins_.selector().update(op, outcome);
        RepairPool<Solution>::update(repairs_.selector(), repair, outcome);
        return candidate;
    }

private:
    const PerturbationSettings& lns_;
    RepairPool<Solution>& repairs_;
    GreedyRepair<Solution>& repair_;
    RuinPool<Solution>& ruins_;
    MoveMixSampler<Solution>& moves_;
};

}  // namespace optimaru

#endif  // OPTIMARU_PERTURBATION_STAGNATION_KICK_HPP
