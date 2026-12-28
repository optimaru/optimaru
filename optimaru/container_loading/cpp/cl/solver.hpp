#ifndef CL_SOLVER_HPP
#define CL_SOLVER_HPP

#include <utility>

#include "cl/model/domain.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solver_config.hpp"

namespace cl {

// Solves container loading with optimaru::Solver: the default constraints, first fit decreasing by
// decode (cl/construct/construction.hpp) and the moves below. The search works on loading orders,
// and a step costs a decode of the one or two lists it touches, from the first place they change.
//
// breakWeightsOf: what the decoder weighs when every place left for an item breaks something, read
// off the constraints of `calculator`. A solve sets it on its problem.
BreakWeights breakWeightsOf(
        const optimaru::DecomposedObjective<ContainerLoadingProblem>& calculator);

// How the moves and the construction compare containers, read off the same constraints. A solve
// sets it on its problem.
ContainerPricing pricingOf(
        const optimaru::DecomposedObjective<ContainerLoadingProblem>& calculator);

class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(4 * itemCount, 200,
    // 1600).
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // A kick tries every place of every list for every ruined item, and each try is a decode.
        // So the kicks are smaller and their polish shorter than the engine's defaults.
        Config() {
            ruin_recreate_max_ruin_count = 12;
            ruin_recreate_polish_steps = 1000;
        }

        // false = the engine's cheapest insertion places what no list holds.
        bool first_fit_decreasing = true;

        // The engine's moves, as relative weights; 0 disables a move. A reversal (2-opt) rarely
        // helps a loading order.
        double relocate_weight = 0.45;
        double list_swap_weight = 0.35;
        double two_opt_weight = 0.05;
        double or_opt_weight = 0.15;

        // EmptyContainerMove: moves all items of one of the least filled containers into the
        // others.
        bool empty_container_moves = true;
        // It picks among this many least filled containers in use.
        int empty_container_candidates = 3;

        // RepackPairMove: loads the items of two containers again, group by group.
        bool repack_moves = true;

        // SwitchContainerMove: moves a load into empty containers of another size or cost that cost
        // no more. Registered only when the containers differ.
        bool switch_container_moves = true;

        // StopOrderMove: puts a loading order back in stop blocks, with one change inside a block.
        // Registered only when at least two items have an unloadOrder.
        bool stop_order_moves = true;

        // Only when at least half the items have an unloadOrder: how often a small move puts an
        // item next to one of its nearby items, those of the same stop and the neighbouring stops,
        // closest in volume first. A kick then tries only the places next to them. 0 = off.
        double nearby_probability = 0.8;
        int nearby_size = 20;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: sets the loading orders, the derived fields and problem.score. The lists the
    // problem comes with are the start; only the items in no list are constructed. Throws
    // std::invalid_argument for a problem ScoreCalculator::prepare refuses.
    void solve(ContainerLoadingProblem& problem);

    // The same solve, scored by the caller's assembly (cl/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains problem.score. One start only:
    // parallel_solver_count is ignored.
    void solve(ContainerLoadingProblem& problem,
               optimaru::DecomposedObjective<ContainerLoadingProblem>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace cl

#endif  // CL_SOLVER_HPP
