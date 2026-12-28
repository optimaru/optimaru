#ifndef OP_SOLVER_HPP
#define OP_SOLVER_HPP

#include <utility>

#include "op/model/domain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace op {

// Solves an order picking problem with optimaru::Solver: the default constraints, the built-in list
// moves (relocate, swap, 2-opt, or-opt, tail swap) with partners drawn by walking distance, ruin
// and recreate, and the order-consolidation move.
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

        // Moves whole orders between trolleys (OrderConsolidateMove in solver.cpp): one pick to
        // another trolley splits its order, which costs 1000 and is nearly always rejected.
        bool order_consolidate_moves = true;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: writes the best pick lists, the derived fields and solution.score.
    void solve(OrderPickingSolution& solution);

    // The same solve, scored by the caller's assembly (op/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains solution.score. One start only:
    // parallel_solver_count is ignored. order_consolidate_moves needs one of the four default
    // components in the assembly, which keep the tables it reads.
    void solve(OrderPickingSolution& solution,
               optimaru::DecomposedObjective<OrderPickingSolution>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace op

#endif  // OP_SOLVER_HPP
