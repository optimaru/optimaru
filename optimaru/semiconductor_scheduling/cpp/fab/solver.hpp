#ifndef FAB_SOLVER_HPP
#define FAB_SOLVER_HPP

#include <utility>

#include "fab/catalog/moves.hpp"
#include "fab/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solver_config.hpp"

namespace fab {

// Solves a semiconductor schedule with optimaru::Solver: the default constraints, simulated
// annealing over the decoded values, a guided change move and the priority swap.
//
//   1. The start: the seed state of `assignments` (seedState) with warmStart, else the default
//      machines (defaultChoices) with the rows ranked in order. A seed that assigns every operation
//      is complete: while every row holds its values, `assignments` is scored as given.
//   2. The search. Of several parallel starts (seed + i) the strictly best wins.
//   3. The result: the seed as given if the best values are the seed's, else their decode with
//      batch ids; the score, makespan and totals in data mode; warmStart = false.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. time_limit 0 returns the start unchanged.
    // history_length 0 (LATE_ACCEPTANCE) = clamp(16 * rows, 400, 3200).
    struct Config : optimaru::SolverConfigBase<Score>,
                    optimaru::RuinRecreateConfig,
                    optimaru::AcceptanceConfig {
        // Ruin and recreate is off: it decodes once for every value of every ruined row. Simulated
        // annealing starts at the automatic temperature: hard 0, soft 1% of the start's soft score.
        // Tuned on the benchmark: late acceptance stalls within a second.
        Config() {
            ruin_recreate = false;
            rule = optimaru::AcceptanceRule::SimulatedAnnealing;
        }

        // The moves. A change move takes another machine for the row with machine_move_probability,
        // else shifts its rank by 1 to 8. swap_weight, the engine's swap of whole values, is off.
        // own_moves are those of move/custom/, each with its own switch; custom_move_probability is
        // the share of the steps left by the built-in strategies that they and the small moves
        // divide equally.
        double change_weight = 1.0;
        double swap_weight = 0.0;
        double machine_move_probability = 0.55;
        optimaru::OwnMoves<CatalogMoves> own_moves;
        double custom_move_probability = 0.45;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place (see above). If the search throws, for example because the decoder gives up,
    // the schedule keeps its assignments and is back in data mode. This holds for both overloads.
    void solve(SemiconductorSchedule& schedule);

    // The same solve, scored by the caller's assembly (fab/constraints.hpp). The calculator stays
    // on the final assignments, so constraint_totals() explains schedule.score; makespan and the
    // totals always come from every constraint. One start only: parallel_solver_count is ignored.
    void solve(SemiconductorSchedule& schedule,
               optimaru::DecomposedObjective<SemiconductorSchedule>& calculator);

    const Config& config() const { return config_; }

private:
    // The rest of solve(schedule) after beginSearch().
    void searchFromBegun(SemiconductorSchedule& schedule);
    void runSingle(SemiconductorSchedule& schedule,
                   optimaru::Objective<SemiconductorSchedule>& calculator) const;

    Config config_;
};

// The search state, for the tests and the bindings.

// Step 1 of Solver::solve: fills rows[*].value and the seed fields, and sets searching.
void beginSearch(SemiconductorSchedule& schedule);
// Step 3 of Solver::solve: writes the assignments and the default data-mode score, and clears
// searching and warmStart.
void endSearch(SemiconductorSchedule& schedule);

}  // namespace fab

#endif  // FAB_SOLVER_HPP
