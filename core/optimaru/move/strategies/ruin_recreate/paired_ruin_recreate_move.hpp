// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_PAIRED_RUIN_RECREATE_MOVE_HPP
#define OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_PAIRED_RUIN_RECREATE_MOVE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/move/strategies/ruin_recreate/recreate/repair.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/count.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/removal_gain.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin_recreate_step.hpp"
#include "optimaru/select/scheme.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/snapshot.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// A ruin and a repair of the caller with the size and the weight of the move
// they make, checked as they are added (add_ruin_recreate_move of Solver and,
// in a move library, of LibraryMoves).
template <typename Solution>
struct AddedPair {
    AddedPair(std::string its_name, std::unique_ptr<RuinOperator<Solution>> its_ruin,
              std::unique_ptr<RepairOperator<Solution>> its_repair, RuinSize its_size,
              double its_weight)
        : name(std::move(its_name)),
          ruin(std::move(its_ruin)),
          repair(std::move(its_repair)),
          size(its_size),
          weight(its_weight) {
        if (!ruin || !repair) {
            throw std::invalid_argument("the move " + name + " needs a ruin and a repair");
        }
        check_move_weight(name, weight);
        if (size.by_mean ? !(std::isfinite(size.mean_count) && size.mean_count >= 1.0)
                         : size.max_count < 1) {
            throw std::invalid_argument("the ruin size of the move " + name + " must be 1 or more");
        }
    }

    std::string name;
    std::unique_ptr<RuinOperator<Solution>> ruin;
    std::unique_ptr<RepairOperator<Solution>> repair;
    RuinSize size;
    double weight;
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

#endif  // OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_PAIRED_RUIN_RECREATE_MOVE_HPP
