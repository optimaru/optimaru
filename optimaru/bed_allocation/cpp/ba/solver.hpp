#ifndef BA_SOLVER_HPP
#define BA_SOLVER_HPP

#include <utility>

#include "ba/catalog/moves.hpp"
#include "ba/model/domain.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace ba {

// Solves a bed plan with optimaru::Solver: the default constraints, a construction and the moves
// below.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(8 * stay count, 8000,
    // 12000): hard and medium reach 0 within milliseconds, and a long history helps the soft level
    // (tuned on the benchmark at 10 s; 16000 was worse on the largest instance). It is the length
    // of the first stage; see history_growth in solver.cpp.
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // How often swap partners and the related ruin are drawn among stays with nearby dates. 0 =
        // off. Tuned on the benchmark at 10 s; probability 0.8 and size 40 were worse.
        double nearby_probability = 0.4;
        int nearby_size = 20;

        // The moves of move/custom/, each with its own switch:
        // own_moves.on<KempeChainMove>() = false.
        optimaru::OwnMoves<CatalogMoves> own_moves;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place: writes stays[*].bed and plan.score. Every stay ends on a bed or on
    // plan.noBedValue(), never on -1.
    void solve(BedPlan& plan);

    // The same solve, scored by the caller's assembly (ba/constraints.hpp). The calculator stays on
    // the final solution, so constraint_totals() explains plan.score. One start only:
    // parallel_solver_count is ignored. plan.score and on_new_best report each constraint on the
    // level the assembly gave it.
    void solve(BedPlan& plan, optimaru::DecomposedObjective<BedPlan>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

// What a move's `from(context)` can read (optimaru/move/custom/own_moves.hpp).
struct MoveContext {
    const Solver::Config& config;
    const BedPlan& plan;                                       // prepared
    const optimaru::DecomposedObjective<BedPlan>& calculator;  // who is in a bed: members_of(bed)
};

}  // namespace ba

#endif  // BA_SOLVER_HPP
