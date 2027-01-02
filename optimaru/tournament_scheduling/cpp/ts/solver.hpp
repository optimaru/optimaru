#ifndef TS_SOLVER_HPP
#define TS_SOLVER_HPP

#include <utility>

#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"
#include "ts/catalog/moves.hpp"
#include "ts/model/domain.hpp"
#include "ts/score/constraint/common.hpp"

namespace ts {

// Solves a tournament schedule with optimaru::Solver: the default constraints, a construction and
// the moves below.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * assignment count,
    // 400, 3200).
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // The probability that a step runs a best-improvement descent on a pair of nearby
        // assignments (~2 * team count evaluations) instead of a move.
        double descent_weight = 0.0;
        // Weight of ruin and recreate as an ordinary move, judged by the acceptance rule (apart
        // from the kick). 0 = off.
        double ruin_recreate_as_move_weight = 0.0;
        int ruin_recreate_as_move_max_ruin = 12;
        // The share of the steps that may draw a move of move/custom/. 1 = all.
        double custom_move_probability = 1.0;

        // Draw the new team of a change move only from those available that day and not playing
        // yet.
        bool value_hint = false;

        // The moves of move/custom/, each with its own switch.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: writes teamAssignments[*].team and schedule.score. Pinned assignments keep
    // their team.
    void solve(TournamentSchedule& schedule);

    // The same solve, scored by the caller's assembly (ts/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains schedule.score. One start only:
    // parallel_solver_count is ignored. On the default constraints, the same seed and steps end on
    // the same schedule as solve(schedule).
    void solve(TournamentSchedule& schedule,
               optimaru::DecomposedObjective<TournamentSchedule>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

// What a move's `from(context)` can read (optimaru/move/custom/own_moves.hpp).
struct MoveContext {
    const Solver::Config& config;
    const TournamentSchedule& schedule;
    // The assembly's counts, kept current with every move. nullptr when no constraint of the
    // assembly uses them.
    const TeamDays* days;
};

}  // namespace ts

#endif  // TS_SOLVER_HPP
