#ifndef BS_SOLVER_HPP
#define BS_SOLVER_HPP

#include <utility>

#include "bs/model/domain.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solver_config.hpp"

namespace bs {

// Solves a box sizing problem with optimaru::Solver: the default constraints, a greedy construction
// over the sizes (construction.hpp), late acceptance that starts over just below its best
// (accept/reheating_late_acceptance.hpp) and the moves below.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * box count, 100,
    // 800): the search is over sets of sizes, so it follows the candidates, not the parcels.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Ruin and recreate as an ordinary move, judged by the acceptance rule; one costs
        // ~ruinCount * box count evaluations. 0 = off.
        double ruin_recreate_as_move_weight = 0.0;
        int ruin_recreate_as_move_max_ruin = 12;

        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // The share of the steps left by the built-in strategies that the three moves below and the
        // small moves (change, swap) divide equally. 1 = all of them: with the three moves on,
        // three steps in four are theirs.
        double custom_move_probability = 1.0;

        // The moves on the set of sizes (move/custom/). Without them the search keeps the sizes the
        // construction chose.
        bool close_box_moves = true;
        bool open_box_moves = true;
        bool swap_box_moves = true;

        // Late acceptance refills its history with a score just below its best when it stalls.
        // False: plain late acceptance, which only descends to the first set of sizes no single
        // move improves.
        bool reheat = true;

        // No ruin and recreate kicks: a kick re-places the ruined parcels one at a time, and each
        // goes back to its old size.
        Config() { ruin_recreate = false; }
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: constructs (from empty boxes unless problem.warmStart), searches, writes the
    // best boxes and problem.score, and resets problem.warmStart. Throws std::invalid_argument for
    // what ScoreCalculator::prepare and requireSolvable refuse.
    void solve(BoxSizingProblem& problem);

    // The same solve, scored by the caller's assembly (bs/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains problem.score. One start only:
    // parallel_solver_count is ignored. The construction and the moves price the sizes with the
    // assembly's weights of voidVolumeCost, boxCost, boardAreaCost, shippingCost and boxTypeCost.
    void solve(BoxSizingProblem& problem,
               optimaru::DecomposedObjective<BoxSizingProblem>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace bs

#endif  // BS_SOLVER_HPP
