#ifndef CS_SOLVER_HPP
#define CS_SOLVER_HPP

#include <utility>

#include "cs/catalog/moves.hpp"
#include "cs/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace cs {

// Solves a conference schedule with optimaru::Solver: the default constraints, a construction,
// change and swap moves that prefer cells of the talk's type, and restarted local-search runs.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * talkCount, 800,
    // 3200). Each parallel start gets the full time limit.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Consecutive local-search runs that share the time limit. Each starts from the best
        // solution so far with a fresh acceptance history, kick interval and random stream. 1 = a
        // single run. Ignored with a step or stall limit.
        int restart_segments = 8;

        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // The probability of a small ruin and recreate as an ordinary move. One draw costs about
        // ruinCount * slotRoomCount evaluations. Negative = 0.2 / slotRoomCount, tuned on the
        // benchmark at 10 s; 0 = off.
        double ruin_recreate_as_move_weight = -1.0;
        int ruin_recreate_as_move_max_ruin = 12;

        // The probability of a best-improvement descent over one pair of talks; 0 = off.
        double descent_weight = 0.0;

        // The probability of drawing the moved talk among those with a hard violation
        // (ConferenceTallies::isHotTalk); 0 = off.
        double hot_talk_probability = 0.0;

        // The probability that a change move draws a cell that accepts the talk's type. Swaps may
        // still produce other cells.
        double compatible_value_probability = 0.9;

        // The moves of move/custom/, each with its own switch.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place. Pinned talks keep their assignment.
    void solve(ConferenceSchedule& schedule);

    // The same solve, scored by the caller's assembly (cs/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains schedule.score. One start only:
    // parallel_solver_count is ignored.
    void solve(ConferenceSchedule& schedule,
               optimaru::DecomposedObjective<ConferenceSchedule>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace cs

#endif  // CS_SOLVER_HPP
