#ifndef PJS_SOLVER_HPP
#define PJS_SOLVER_HPP

#include <utility>

#include "pjs/catalog/moves.hpp"
#include "pjs/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace pjs {

// Solves a project job schedule with optimaru::Solver: the default constraints, a construction,
// late acceptance with ruin and recreate and the moves of move/custom/.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(16 * allocationCount,
    // 400, 3200). on_new_best reports the levels of the final schedule.score. Keep ruin_recreate
    // on: without the kicks a small instance can stall in a local optimum within milliseconds.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // The probability that a change move keeps the delay near the current one, with a random
        // mode, instead of drawing any (delay, mode) uniformly. Good schedules have small delays,
        // so most uniform draws are wasted. 0 = off.
        double near_current_delay_probability = 0.85;

        // The moves of move/custom/, each with its own switch:
        // own_moves.on<SerialScheduleMove>() = false.
        optimaru::OwnMoves<CatalogMoves> own_moves;
        // The share of the steps left by the built-in strategies that these moves and the small
        // moves divide equally (0.2: the serial schedule move has a tenth of them). That move costs
        // a few passes over the schedule.
        double custom_move_probability = 0.2;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: writes the modeDelay values, the derived dates and schedule.score. Pinned
    // allocations keep their value and need one (std::invalid_argument); an unassigned SOURCE or
    // SINK is first set to (first execution mode, delay 0).
    void solve(ProjectJobSchedule& schedule);

    // The same solve, scored by the caller's assembly (pjs/constraints.hpp). The calculator stays
    // on the final solution, so constraint_totals() explains schedule.score. One start only:
    // parallel_solver_count is ignored.
    void solve(ProjectJobSchedule& schedule,
               optimaru::DecomposedObjective<ProjectJobSchedule>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace pjs

#endif  // PJS_SOLVER_HPP
