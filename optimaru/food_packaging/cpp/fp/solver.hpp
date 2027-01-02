#ifndef FP_SOLVER_HPP
#define FP_SOLVER_HPP

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "fp/catalog/moves.hpp"
#include "fp/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace fp {

// Gives every line without an operator the least-used one (ties: the lowest index), so no two lines
// share one when there are enough. Does nothing without operators.
void assignMissingOperators(PackagingSchedule& schedule);

// Hill climbing over the operators with the job lists fixed: moves single lines to the operator
// that lowers the overlapping cleaning minutes most, until no move helps. Returns whether anything
// changed.
bool improveOperatorAssignment(PackagingSchedule& schedule);

// Solves a schedule with optimaru::Solver: the default constraints, the engine's moves on the job
// lists and ruin and recreate.
//
// The engine searches one variable, so the operators are handled apart: assignMissingOperators
// gives every line one, the engine searches the job lists, and improveOperatorAssignment then
// reassigns them. Config::operator_rounds repeats the last two, each search on its share of the
// time limit.
class Solver {
public:
    // time_limit is the budget of all legs together; the other limits, the seed and the parallel
    // starts are per leg: the best start wins, and all starts of the next leg go on from it.
    // history_length 0 is clamp(8 * unpinned job count, 400, 3200); a stalled search restarts with
    // twice the history, unless the solve starts from a given plan. Kicks are off below 4 movable
    // jobs.
    //
    // Not on SolverConfigBase, which gives target_score and on_new_best one score type: here
    // target_score is the engine's score, and on_new_best reports the three levels of
    // schedule.score, with a step count that restarts with every leg.
    struct Config : optimaru::SharedConfig, optimaru::RuinRecreateConfig {
        // Stop once the best score reaches this engine score (soft = medium * kMediumUnit + soft);
        // {0, -inf} stops at the first feasible solution. The default never fires.
        optimaru::Score target_score = optimaru::Score::unreachable();
        std::function<void(std::int64_t, const Score&)> on_new_best;

        // The number of searches (legs) that share the time budget. The operators are reassigned
        // after each, and the next goes on from its plan. 0 = automatic: 1, or 5 for a solve that
        // goes on from a given plan whose lines share operators.
        int operator_rounds = 0;

        // Relative weights of the moves; 0 turns one off. Relocate has the most: it uses the nearby
        // candidates and fills or empties the unassigned pool. Tuned on the benchmark; more swaps
        // or more segment moves were worse.
        double relocate_weight = 0.55;
        double list_swap_weight = 0.25;
        double two_opt_weight = 0.08;
        double or_opt_weight = 0.07;
        double tail_swap_weight = 0.05;

        // The probability that a swap partner or insertion point is drawn from the nearby_size jobs
        // with the cheapest changeover: cleanup(a, b) + cleanup(b, a), ties by the difference of
        // the ideal ends. The related ruin and the repair use the same lists. 0 = off. Tuned on the
        // benchmark; sizes 20 and 40 and probability 0.5 were worse.
        double nearby_probability = 0.8;
        int nearby_size = 10;

        // The moves of move/custom/, each with its own switch.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: writes the job lists and operators, the jobs' derived fields and
    // schedule.score. Pinned jobs keep their place or stay unassigned.
    void solve(PackagingSchedule& schedule);

    // The same solve, scored by the caller's assembly (fp/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains schedule.score, and an operator
    // assignment that does not score better on it is taken back. One start only:
    // parallel_solver_count is ignored.
    void solve(PackagingSchedule& schedule,
               optimaru::DecomposedObjective<PackagingSchedule>& calculator);

    // The same with one start per calculator (at least one), all of the same assembly. The first
    // one stays on the final solution.
    void solve(PackagingSchedule& schedule,
               const std::vector<std::unique_ptr<optimaru::DecomposedObjective<PackagingSchedule>>>&
                       calculators);

    const Config& config() const { return config_; }

private:
    Config config_;
};

}  // namespace fp

#endif  // FP_SOLVER_HPP
