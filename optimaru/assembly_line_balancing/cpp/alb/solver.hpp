#ifndef ALB_SOLVER_HPP
#define ALB_SOLVER_HPP

#include <utility>

#include "alb/model/domain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace alb {

// Solves an assembly line with optimaru::Solver: the default constraints, a first-fit construction
// (construction.hpp) and the moves below.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * task count, 400,
    // 3200).
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Ruin and recreate as an ordinary move, judged by the acceptance rule; one costs
        // ~ruinCount * station count evaluations. 0 = off.
        double ruin_recreate_as_move_weight = 0.0;
        int ruin_recreate_as_move_max_ruin = 12;

        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // The probability that a change move draws the new station from those the task's
        // precedences and domain allow, instead of from all. 0 = off.
        double value_recommender_probability = 0.5;

        // Weight of the best-improvement descent; ~2 * station count evaluations each. 0 = off.
        double descent_weight = 0.0;

        // The share of the steps left by the built-in strategies that CloseStationMove and the
        // small moves (change, swap) divide equally; the small moves have the rest too. 1:
        // CloseStationMove is drawn on half of those steps.
        double custom_move_probability = 1.0;

        // CloseStationMove: empty one used station in a single move.
        bool close_station_moves = true;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: constructs (from empty stations unless problem.warmStart), searches, writes
    // the best stations and problem.score, and resets problem.warmStart. Throws
    // std::invalid_argument on an invalid problem or a precedence cycle.
    void solve(AssemblyLineBalancingProblem& problem);

    // The same solve, scored by the caller's assembly (alb/constraints.hpp). The calculator stays
    // on the final solution, so constraint_totals() explains problem.score. One start only:
    // parallel_solver_count is ignored.
    void solve(AssemblyLineBalancingProblem& problem,
               optimaru::DecomposedObjective<AssemblyLineBalancingProblem>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace alb

#endif  // ALB_SOLVER_HPP
