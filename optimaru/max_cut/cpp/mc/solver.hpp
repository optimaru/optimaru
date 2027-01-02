#ifndef MC_SOLVER_HPP
#define MC_SOLVER_HPP

#include <utility>

#include "mc/catalog/moves.hpp"
#include "mc/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace mc {

// Solves a max-cut problem with optimaru::Solver: the default constraints, a start partition (see
// solve()) and the engine's own moves. A change flips one vertex, a swap exchanges two of different
// sides; fixed vertices never move.
//
// With an exact size (MaxCutProblem::exactSize()) the search never changes the side sizes: whatever
// the Config says, it only swaps, without ruins and descent. A start of the wrong size keeps its
// size and its hard cost, also when fixed vertices unbalance the default start.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * vertex count, 400,
    // 3200); a stalled search restarts with twice the history, unless it starts from a seed. Ruin
    // and recreate is ignored with an exact size.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Ruin and recreate as an ordinary move, judged by the acceptance rule. 0 = off; ignored
        // with an exact size.
        double ruin_recreate_as_move_weight = 0.0;
        int ruin_recreate_as_move_max_ruin = 12;

        // Relative weights of the moves; 0 turns one off. An exact size forces 0 and 1.
        double change_weight = 0.8;
        double swap_weight = 0.2;

        // Weight of the best-improvement descent. 0 = off; ignored with an exact size.
        double descent_weight = 0.0;

        // The moves of move/custom/, each with its own switch. There are none yet.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: builds the start partition, searches, writes the best partition,
    // problem.score and problem.scored, and resets problem.warmStart. Throws std::invalid_argument
    // on an invalid problem.
    //
    // In the start partition an unassigned vertex takes its fixed side, else index % 2. Without
    // warmStart all sides are cleared first; with it the given ones stay, even one that contradicts
    // a fixed side.
    void solve(MaxCutProblem& problem);

    // The same solve, scored by the caller's assembly (mc/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains problem.score. One start only:
    // parallel_solver_count is ignored.
    void solve(MaxCutProblem& problem, optimaru::DecomposedObjective<MaxCutProblem>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

// What a move's `from(context)` can read (optimaru/move/custom/own_moves.hpp).
struct MoveContext {
    const Solver::Config& config;
    const MaxCutProblem& problem;  // every vertex has a side. A move keeps an exactSize()
};

}  // namespace mc

#endif  // MC_SOLVER_HPP
