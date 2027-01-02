#ifndef SLS_SOLVER_HPP
#define SLS_SOLVER_HPP

#include <utility>

#include "sls/catalog/moves.hpp"
#include "sls/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace sls {

// Solves a league schedule with optimaru::Solver: the default constraints, a construction, change
// and swap moves, the moves of move/custom/ and ruin and recreate.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(32 * matches, 400,
    // 3200); a stalled search restarts with twice the history, unless the solve starts from a given
    // solution.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // How many near matches each match keeps: those that share a team, closest grounds first.
        // Swaps and the related ruin use them. 0 = automatic: 4 * teams, which covers all that
        // share a team; negative = off.
        int nearby_size = 0;
        double nearby_probability = 0.95;

        // A move takes the costliest of this many random matches, by its part of the soft
        // constraints at their weights. 0 or 1 = any match. While a hard constraint is violated,
        // any match is taken.
        int costliest_match_sample = 4;

        // The moves of move/custom/, each with its own switch:
        // own_moves.on<KempeChainMove>() = false.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: writes matches[*].round and schedule.score.
    void solve(LeagueSchedule& schedule);

    // The same solve, scored by the caller's assembly (sls/constraints.hpp). The calculator stays
    // on the final solution, so constraint_totals() explains schedule.score. One start only:
    // parallel_solver_count is ignored. costliest_match_sample uses the caller's soft constraints
    // and weights.
    void solve(LeagueSchedule& schedule, optimaru::DecomposedObjective<LeagueSchedule>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

// What a move's `from(context)` can read (optimaru/move/custom/own_moves.hpp).
struct MoveContext {
    const Solver::Config& config;
    const LeagueSchedule& schedule;  // prepared
    // Who plays in a round: members_of(round).
    const optimaru::DecomposedObjective<LeagueSchedule>& calculator;
};

}  // namespace sls

#endif  // SLS_SOLVER_HPP
