#ifndef ES_SOLVER_HPP
#define ES_SOLVER_HPP

#include <memory>
#include <utility>
#include <vector>

#include "es/catalog/moves.hpp"
#include "es/model/domain.hpp"
#include "es/move/custom/penalized_employees.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solver_config.hpp"

namespace es {

// Solves a roster with optimaru::Solver: the default constraints, a construction and the moves
// below.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length is 400, without an automatic
    // size: 0 is refused. parallel_solver_count holds for solve(schedule); solve(schedule,
    // calculator) runs one start.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        Config() { history_length = 400; }

        // The share of the time budget, in [0, 0.9), kept for a greedy repair of hard violations
        // after the local search. The total stays within time_limit. At 0 the repair runs only when
        // the search stops before the time limit. Useful when the search ends a few points short of
        // feasible.
        double greedy_repair_budget_fraction = 0.0;

        // Prefer employees who have the skill and are available, and shifts of employees with a
        // hard violation. False = uniform random moves.
        bool guided_moves = true;
        bool employee_greedy_construction = true;

        // The probability that a step is a small ruin and recreate, judged by the acceptance rule
        // and rolled back when rejected. It draws from the same ruin operators as the kick, which
        // runs only on stagnation.
        double ruin_recreate_as_move_weight = 0.0;
        int ruin_recreate_as_move_max_ruin = 12;

        // The probability that a step is a best-improvement descent over a pair of nearby shifts:
        // every employee for each, and their swap, until nothing improves. About 2 * employees
        // evaluations. It only improves, so it skips the acceptance rule. Tuned on the benchmark;
        // above about 0.05 it takes too much time from the other moves.
        double descent_weight = 0.02;
        int descent_max_sweeps = 4;

        // Prefer shifts that start at about the same time (|start - start| in minutes) for swap
        // partners, descent pairs and the related ruin: that is where overlap, one shift a day and
        // rest matter. The list size follows from the busiest 24 hours.
        bool nearby_shifts = true;
        // Tuned on the benchmark. 0.8 is better for about 1000 shifts and more, but worse for small
        // rosters: swaps within a day cannot change the costs on dates.
        double nearby_shifts_probability = 0.65;

        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // The numbers of the moves in move/custom/, beside change and swap. Their switches are in
        // own_moves below.
        int smart_change_candidate_count = 6;
        // The greedy repair of hard violations after the search.
        bool employee_day_repair_moves = true;
        bool employee_run_repair_moves = true;
        int employee_run_repair_max_days = 3;
        int employee_window_max_days = 3;
        // How many partners a window move tries (move/custom/employee_window_swap_move.hpp). More
        // than 1: each swap is scored and the best proposed. 1: proposed unscored.
        int employee_window_partners = 1;
        // Draw the partners from the employees eligible for the seed shift. The window's other
        // shifts are not checked.
        bool employee_window_eligible_partners = false;
        // How often the use case's own moves get a step. Window swaps cost much more than change
        // and swap and would otherwise take over. Tuned on the benchmark.
        double custom_move_probability = 0.30;
        bool employee_ruin_moves = true;

        // For ordered lists; unused here.
        double relocate_weight = 0.5;
        double list_swap_weight = 0.3;
        double two_opt_weight = 0.2;
        double or_opt_weight = 0.0;
        double tail_swap_weight = 0.0;

        // The moves of move/custom/*_move.hpp, each with its own switch:
        // own_moves.on<UnassignMove>() = true.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves at the default constraints, each parallel start with a calculator of its own. The
    // final schedule.score is ScoreCalculator::score.
    void solve(EmployeeSchedule& schedule);

    // The same solve, scored by the caller's assembly (es/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains schedule.score. One start only:
    // parallel_solver_count is ignored. The moves are guided by the calculator's penalized_units().
    void solve(EmployeeSchedule& schedule,
               optimaru::DecomposedObjective<EmployeeSchedule>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

// What a move's `from(context)` can read (optimaru/move/custom/own_moves.hpp).
struct MoveContext {
    const Solver::Config& config;
    const EmployeeSchedule& schedule;
    // Per shift, who can work it (move/custom/eligible_employees.hpp); empty without guided_moves.
    const std::shared_ptr<const std::vector<std::vector<int>>>& eligible;
    // The employees with a hard violation, and the shifts of one employee.
    const PenalizedGetter& penalized;
    const ShiftsOfGetter& shiftsOf;
};

}  // namespace es

#endif  // ES_SOLVER_HPP
