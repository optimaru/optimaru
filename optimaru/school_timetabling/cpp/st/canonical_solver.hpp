#ifndef ST_CANONICAL_SOLVER_HPP
#define ST_CANONICAL_SOLVER_HPP

#include <memory>
#include <utility>
#include <vector>

#include "st/catalog/moves.hpp"
#include "st/model/canonical_domain.hpp"
#include "st/score/calculation/objective_weights.hpp"
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver_config.hpp"

namespace st::canon {

// Solves a timetable with optimaru::Solver: the default constraints, a construction that places the
// hardest lessons first, and moves that draw allowed slots, lessons with a hard violation and swap
// partners of the same class.
class Solver {
public:
    // Shared settings: optimaru/solver_config.hpp. history_length 0 = clamp(4 * lesson count, 400,
    // 3200).
    struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
        // Ruin and recreate as an ordinary move, judged by the acceptance rule. 0 = off.
        double ruin_recreate_as_move_weight = 0.0;
        int ruin_recreate_as_move_max_ruin = 12;

        // Weight of the best-improvement descent over a nearby lesson pair; ~2 * slot count
        // evaluations each. 0 = off.
        double descent_weight = 0.0;
        int descent_max_sweeps = 4;

        // Relative weights of the moves; 0 turns one off.
        double change_weight = 0.75;
        double swap_weight = 0.25;

        // The probability that the moved lesson is drawn from those behind a hard violation, while
        // there are any. 0 = off.
        double hot_lesson_probability = 0.7;

        // The moves of move/custom/, each with its own switch, e.g.
        // own_moves.on<KempeChainMove>() = false.
        optimaru::OwnMoves<CatalogMoves> own_moves;

        // Swap partners SmartClassSwapMove compares.
        int smart_class_swap_candidates = 8;

        // Slots ReassignMove tries for an unassigned lesson, more than the swap's k because few
        // slots of a full timetable are free of clashes. Tuned on the benchmark at 10 s.
        int reassign_candidates = 32;

        // Lessons of one class are nearby. A class's week is often full: a change then makes a
        // class conflict, a swap within the class does not.
        bool same_class_nearby = true;
        // The probability that a swap partner is drawn from the nearby list. Tuned on the benchmark
        // at 10 s.
        double same_class_nearby_probability = 0.5;

        // The soft weights of solve(table). solve(table, calculator) ignores them.
        ObjectiveWeights weights;
    };

    Solver() = default;
    explicit Solver(Config config) : config_(std::move(config)) {}

    // Solves in place on the default constraints: writes the lessons' slots and table.score. Pinned
    // lessons keep their slot.
    void solve(Timetable& table);

    // The same solve, scored by the caller's assembly (st/canonical_constraints.hpp). The
    // calculator stays on the final solution, so constraint_totals() explains table.score. One
    // start only: parallel_solver_count is ignored. Lessons may stay unassigned when no
    // unassignedLessonsCost of the assembly is hard.
    void solve(Timetable& table, optimaru::DecomposedObjective<Timetable>& calculator);

    const Config& config() const { return config_; }

private:
    Config config_;
};

// What a move's `from(context)` can read (optimaru/move/custom/own_moves.hpp).
struct MoveContext {
    const Solver::Config& config;
    const Timetable& table;  // prepared
    const optimaru::DecomposedObjective<Timetable>& calculator;
    std::shared_ptr<std::vector<std::vector<int>>> allowedSlots;  // per lesson
    const std::vector<int>& classOf;                              // per lesson
    const std::vector<std::vector<int>>& lessonsOfClass;
    bool mayUnassign;  // no unassignedLessonsCost of the calculator is hard
};

}  // namespace st::canon

#endif  // ST_CANONICAL_SOLVER_HPP
