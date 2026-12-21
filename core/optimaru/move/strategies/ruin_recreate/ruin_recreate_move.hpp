// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_RECREATE_MOVE_HPP
#define OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_RECREATE_MOVE_HPP

#include <algorithm>
#include <cstdint>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/move/select/scheme.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/removal_gain.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/count.hpp"
#include "optimaru/solution/snapshot.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin_recreate_step.hpp"

namespace optimaru {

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

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_RECREATE_MOVE_HPP
