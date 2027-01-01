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
#include "optimaru/move/strategies/ruin_recreate/ruin/count.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/pool.hpp"
#include "optimaru/select/scheme.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// What the solver does when the search has stalled (the ALNS iteration): one large ruin from the
// pool, the greedy or regret-k recreate, and a short hill-climbing polish. The result becomes the
// current solution whatever its score; the outcome only adapts the ruin weights. Solver::run
// decides when.
template <typename Solution>
class StagnationKick {
public:
    StagnationKick(const PerturbationSettings& settings, RepairPool<Solution>& repairs,
                   RuinPool<Solution>& ruins, MoveMixSampler<Solution>& moves)
        : settings_(settings),
          repairs_(repairs),
          repair_(repairs.greedy()),
          ruins_(ruins),
          moves_(moves) {}

    // Share of the kicks that start from the best solution instead of the current one.
    static constexpr double kFromBest = 0.5;

    // A kick may always take this many: a fraction of a small problem is too little to leave a
    // local optimum.
    static constexpr int kFewEntities = 6;

    // One kick; returns the score of the solution it leaves in place.
    Score apply(OperatorContext<Solution>& ctx, const Score& current_score, const Score& best_score,
                std::mt19937_64& rng) {
        Editor<Solution>& editor = ctx.editor;
        const int n = ruin_candidate_count(ctx);
        const double largest = std::max(settings_.max_ruin_fraction,
                                        static_cast<double>(kFewEntities) / std::max(n, 1));
        const int ruin_count = kick_ruin_count(
                static_cast<int>(random_real(rng, settings_.min_ruin_fraction, largest) * n), n,
                settings_.max_ruin_count);

        int op = ruins_.selector().select(rng);
        std::vector<int> ruined = ruins_.operators()[op]->select_ruin_set(ctx, ruin_count, rng);
        // A custom ruin may return duplicates or pinned entities.
        repair_.dedupe(editor, ruined, n);
        repair_.ruin(editor, ruined);
        const int repair = repairs_.select(repairs_.selector(), rng);
        repairs_.recreate(repair, editor, ruined, rng, ctx.stop_requested);

        // Polish first, so that the outcome below reflects the kick's real potential.
        Score candidate = editor.score();
        for (std::int64_t i = 0; i < settings_.polish_steps; ++i) {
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
        // "accepted" = the kick held the current score.
        const MoveOutcome outcome =
                classify_outcome(candidate, current_score, best_score, candidate == current_score);
        ruins_.selector().update(op, outcome);
        RepairPool<Solution>::update(repairs_.selector(), repair, outcome);
        return candidate;
    }

private:
    const PerturbationSettings& settings_;
    RepairPool<Solution>& repairs_;
    GreedyRepair<Solution>& repair_;
    RuinPool<Solution>& ruins_;
    MoveMixSampler<Solution>& moves_;
};

}  // namespace optimaru

#endif  // OPTIMARU_PERTURBATION_STAGNATION_KICK_HPP
