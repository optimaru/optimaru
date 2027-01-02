#ifndef KS_SOLVER_HPP
#define KS_SOLVER_HPP

#include <utility>

#include "ks/catalog/moves.hpp"
#include "ks/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace ks {

// Solves a knapsack with optimaru::Solver: the default constraints, a greedy construction
// (construction.hpp) and the moves below.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * item count, 400,
    // 3200); a stalled search restarts with twice the history, unless it starts from a seed.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Ruin and recreate as an ordinary move, judged by the acceptance rule: a few items become
        // undecided and are decided again. It makes the two-for-one exchanges at the capacity that
        // late acceptance needs to leave a local optimum, for only ~2 * ruinCount evaluations. 0 =
        // off.
        double ruin_recreate_as_move_weight = 0.05;
        int ruin_recreate_as_move_max_ruin = 12;

        // Relative weights of the moves; 0 turns one off. A change flips one item; a swap trades a
        // selected item for an unselected one, which keeps the load near the capacity.
        double change_weight = 0.5;
        double swap_weight = 0.5;

        // Weight of the best-improvement descent. 0 = off.
        double descent_weight = 0.0;

        // The probability that a swap draws its partner among the items of similar weight, so that
        // the load changes little. 0 = off.
        double nearby_probability = 0.0;
        int nearby_size = 20;

        // The moves of move/custom/, each with its own switch:
        // own_moves.on<CoreRepackMove>() = false.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: constructs (from an empty selection unless problem.warmStart), searches,
    // writes the best selection and problem.score, and resets problem.warmStart. Throws
    // std::invalid_argument on an invalid problem.
    void solve(KnapsackProblem& problem);

    // The same solve, scored by the caller's assembly (ks/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains problem.score. One start only:
    // parallel_solver_count is ignored.
    void solve(KnapsackProblem& problem,
               optimaru::DecomposedObjective<KnapsackProblem>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

// What a move's `from(context)` can read (optimaru/move/custom/own_moves.hpp).
struct MoveContext {
    const Solver::Config& config;
    const KnapsackProblem& problem;  // constructed: every item is decided
};

}  // namespace ks

#endif  // KS_SOLVER_HPP
