#ifndef FL_SOLVER_HPP
#define FL_SOLVER_HPP

#include <utility>

#include "fl/model/domain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace fl {

// Solves a facility location problem with optimaru::Solver: the default constraints, the engine's
// construction and the moves below.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * consumerCount, 400,
    // 3200); a stalled search restarts with twice the history, unless it starts from a given
    // assignment.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Ruin and recreate as an ordinary move, judged by the acceptance rule. One costs
        // ~ruinCount * facilityCount evaluations: keep weight * facilityCount near 0.2. 0 = off.
        double ruin_recreate_as_move_weight = 0.0;
        int ruin_recreate_as_move_max_ruin = 12;

        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // The probability that a swap partner (and the LNS related ruin) is drawn among nearby
        // consumers, by the distance in degrees. 0 = off.
        double nearby_probability = 0.0;
        int nearby_size = 20;

        // The probability that a change move draws the new facility from the consumer's
        // value_recommender_keep nearest instead of from all. 0 = off.
        double value_recommender_probability = 0.0;
        int value_recommender_keep = 8;

        // Weight of the best-improvement descent over a nearby pair (every value of both and their
        // swap); ~2 * facilityCount evaluations each. 0 = off.
        double descent_weight = 0.0;

        // The share of the steps left by the built-in strategies that the custom moves and the
        // small moves (change, swap) divide equally; the small moves have the rest too. 1: with
        // three custom moves, each is drawn on a quarter of those steps.
        double custom_move_probability = 1.0;

        // CloseFacilityMove: empty one used facility in a single move.
        bool close_facility_moves = true;
        // How many of a consumer's nearest facilities the custom moves look at when they close its
        // facility. 0 switches CloseFacilityMove, SwapFacilityMove and ResiteFacilitiesMove off.
        int close_facility_keep = 8;
        // The probability that the consumers of an emptied facility go together to one other site
        // instead of being spread over the open ones.
        double close_facility_migrate_probability = 0.25;

        // SwapFacilityMove: open a closed facility and close the one that serves its surroundings,
        // in a single move. Without it the search keeps the facilities it first settled on.
        bool swap_facility_moves = true;

        // OpenFacilityMove: open a closed facility and let it take the consumers nearer to it. It
        // reaches a solution with one facility more, as ResiteFacilitiesMove does. Off: it made a
        // solve from nothing worse; try it where a search has to add a facility.
        bool open_facility_moves = false;

        // ResiteFacilitiesMove: open and close up to two facilities each around one consumer, then
        // settle who goes where.
        bool resite_facility_moves = true;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: starts from consumers[*].facility (-1 = placed by the construction), writes
    // the best assignment and problem.score. Throws std::invalid_argument on an invalid problem.
    void solve(FacilityLocationProblem& problem);

    // The same solve, scored by the caller's assembly (fl/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains problem.score. One start only:
    // parallel_solver_count is ignored.
    void solve(FacilityLocationProblem& problem,
               optimaru::DecomposedObjective<FacilityLocationProblem>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace fl

#endif  // FL_SOLVER_HPP
