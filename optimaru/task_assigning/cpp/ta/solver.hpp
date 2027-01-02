#ifndef TA_SOLVER_HPP
#define TA_SOLVER_HPP

#include <utility>

#include "ta/catalog/moves.hpp"
#include "ta/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace ta {

// Solves a task assignment with optimaru::Solver: the default constraints, a cheapest-insertion
// construction and the list moves below.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * task count, 400,
    // 3200).
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Relative weights of the moves; 0 turns one off.
        double relocate_weight = 0.4;
        double list_swap_weight = 0.3;
        double two_opt_weight = 0.1;
        double or_opt_weight = 0.1;
        double tail_swap_weight = 0.1;

        // The moves of move/custom/, each with its own switch.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: writes employees[*].tasks, the derived task fields and solution.score. The
    // construction assigns every task.
    void solve(TaskAssigningSolution& solution);

    // The same solve, scored by the caller's assembly (ta/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains solution.score. One start only:
    // parallel_solver_count is ignored.
    void solve(TaskAssigningSolution& solution,
               optimaru::DecomposedObjective<TaskAssigningSolution>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace ta

#endif  // TA_SOLVER_HPP
