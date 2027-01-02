#ifndef MS_SOLVER_HPP
#define MS_SOLVER_HPP

#include <utility>

#include "ms/catalog/moves.hpp"
#include "ms/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace ms {

// Solves a meeting schedule with optimaru::Solver: the default constraints, a construction, change
// and swap moves, and ruin and recreate.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(128 * assignmentCount,
    // 3200, 6400): the attendance conflicts dominate the objective, and only a long acceptance
    // history gets from one packing without them to the next. Near-current start grains and swaps
    // between meetings that share attendees made results worse on the benchmark.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // The probability per step of a small ruin and recreate as an ordinary move, besides the
        // kicks. One repair costs about ruinCount * grainRoomCount evaluations, so keep it far
        // below 1. Tuned on the benchmark at 10 s; 0 = off.
        double ruin_recreate_as_move_weight = 2e-4;
        int ruin_recreate_as_move_max_ruin = 12;

        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // The probability that a change move draws a start that keeps the meeting within one day; 0
        // = off. Tuned on the benchmark at 10 s: at 1.0 the search loses starts it needs on the way
        // to better schedules.
        double day_fit_value_probability = 0.8;

        // The moves of move/custom/, each with its own switch.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place. Pinned assignments keep their value.
    void solve(MeetingSchedule& schedule);

    // The same solve, scored by the caller's assembly (ms/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains schedule.score. One start only:
    // parallel_solver_count is ignored.
    void solve(MeetingSchedule& schedule,
               optimaru::DecomposedObjective<MeetingSchedule>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace ms

#endif  // MS_SOLVER_HPP
