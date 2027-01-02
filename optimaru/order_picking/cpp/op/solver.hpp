#ifndef OP_SOLVER_HPP
#define OP_SOLVER_HPP

#include <utility>

#include "op/catalog/moves.hpp"
#include "op/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace op {

// Solves an order picking problem with optimaru::Solver: the default constraints, the built-in list
// moves (relocate, swap, 2-opt, or-opt, tail swap) with partners drawn by walking distance, ruin
// and recreate, and the moves of move/custom/.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(4 * pick task count,
    // 200, 1600).
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // A kick replaces the current solution and resets the acceptance. A late one leaves the
        // slow descent of the walking distance uninterrupted; tuned on the benchmark.
        Config() { ruin_recreate_unimproved_step_trigger = 50000; }

        // Relative weights of the moves; 0 turns one off.
        double relocate_weight = 0.40;
        double list_swap_weight = 0.25;
        double two_opt_weight = 0.15;
        double or_opt_weight = 0.10;
        double tail_swap_weight = 0.10;

        // Move partners are drawn from the nearest `distance_nearby_size` picks with this
        // probability; the related ruin uses the same distance. The size was tuned on the
        // benchmark: a smaller one leaves too few partners on other trolleys.
        bool distance_nearby = true;
        double distance_nearby_probability = 0.5;
        int distance_nearby_size = 24;

        // The moves of move/custom/, each with its own switch:
        // own_moves.on<OrderConsolidateMove>() = false.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: writes the best pick lists, the derived fields and solution.score.
    void solve(OrderPickingSolution& solution);

    // The same solve, scored by the caller's assembly (op/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains solution.score. One start only:
    // parallel_solver_count is ignored. OrderConsolidateMove needs a component in the assembly that
    // keeps the table it reads (TrolleyLoads), as the default ones do.
    void solve(OrderPickingSolution& solution,
               optimaru::DecomposedObjective<OrderPickingSolution>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

// What a move's `from(context)` can read (optimaru/move/custom/own_moves.hpp).
struct MoveContext {
    const Solver::Config& config;
    const OrderPickingSolution& solution;
    // What the constraints keep: shared_context<detail::TrolleyLoads>().
    const optimaru::DecomposedObjective<OrderPickingSolution>& calculator;
};

}  // namespace op

#endif  // OP_SOLVER_HPP
