#ifndef FCS_SOLVER_HPP
#define FCS_SOLVER_HPP

#include <utility>

#include "fcs/catalog/moves.hpp"
#include "fcs/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace fcs {

// Solves a flight crew schedule with optimaru::Solver: the default constraints, change and swap
// moves, and ruin and recreate.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(4 * seat count, 400,
    // 3200). Ruin and recreate matters here: without its kicks a small instance can stay in a local
    // optimum.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // The moves of move/custom/, each with its own switch.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: sets every seat's employee and schedule.score. Pinned seats keep their
    // employee.
    void solve(FlightCrewSchedule& schedule);

    // The same solve, scored by the caller's assembly (fcs/constraints.hpp). The calculator stays
    // on the final solution, so constraint_totals() explains schedule.score. One start only:
    // parallel_solver_count is ignored.
    void solve(FlightCrewSchedule& schedule,
               optimaru::DecomposedObjective<FlightCrewSchedule>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace fcs

#endif  // FCS_SOLVER_HPP
