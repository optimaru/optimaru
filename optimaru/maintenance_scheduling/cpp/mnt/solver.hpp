#ifndef MNT_SOLVER_HPP
#define MNT_SOLVER_HPP

#include <utility>

#include "mnt/catalog/moves.hpp"
#include "mnt/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace mnt {

// Solves a maintenance schedule with optimaru::Solver: the default constraints, a construction,
// change and swap moves, the moves of move/custom/ and ruin and recreate.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * jobs, 400, 3200); a
    // stalled search restarts with twice the history, unless the solve starts from a given
    // solution.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Tuned on the benchmark: the guided moves converge sooner and need bigger kicks.
        Config() {
            ruin_recreate_min_ruin_fraction = 0.20;
            ruin_recreate_max_ruin_fraction = 0.60;
            ruin_recreate_max_ruin_count = 24;
        }

        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // Ruin and recreate as an ordinary move, judged by the acceptance rule: the share of steps
        // (engine StrategySettings::ruin_recreate_weight). 0 = off.
        double ruin_recreate_as_move_weight = 0.0;
        int ruin_recreate_as_move_max_ruin = 12;

        // Descent over a pair of jobs (engine StrategySettings::descent_weight): tries every
        // crewDate of both and their swap, and repeats until neither improves. 0 = off.
        double descent_weight = 0.0;
        int descent_max_sweeps = 4;

        // The probability that a change move draws a date from the job's own window, from
        // minStartDate to idealEndDate. 0 = always from all (date, crew) pairs.
        double window_value_probability = 1.0;
        // The probability that a move starts from a job in a tag conflict. 0 = off.
        double hot_job_probability = 0.5;
        // How many random crews a guided change move tries to find one that is free for the whole
        // job. 0 = any crew.
        int free_crew_candidates = 4;

        // The moves of move/custom/, each with its own switch.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: writes jobs[*].crewDate and schedule.score. Pinned jobs keep their
    // assignment.
    void solve(MaintenanceSchedule& schedule);

    // The same solve, scored by the caller's assembly (mnt/constraints.hpp). The calculator stays
    // on the final solution, so constraint_totals() explains schedule.score. One start only:
    // parallel_solver_count is ignored, and so are window_value_probability, hot_job_probability
    // and free_crew_candidates, which aim at the default constraints.
    void solve(MaintenanceSchedule& schedule,
               optimaru::DecomposedObjective<MaintenanceSchedule>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

// What a move's `from(context)` can read (optimaru/move/custom/own_moves.hpp).
struct MoveContext {
    const Solver::Config& config;
    const MaintenanceSchedule& schedule;
    // The live calculator: which jobs are where, and the shared contexts of its constraints.
    const optimaru::DecomposedObjective<MaintenanceSchedule>& calculator;
};

}  // namespace mnt

#endif  // MNT_SOLVER_HPP
