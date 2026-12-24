// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_CUSTOM_OPERATORS_HPP
#define OPTIMARU_MOVE_CUSTOM_OPERATORS_HPP

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solution/editor.hpp"
// The plugin point only, never the select/schemes.hpp umbrella: that
// one includes settings.hpp, which includes this header's scheme back.
#include "optimaru/select/scheme.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/count.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// Pluggable operators: custom moves registered via Solver::add_move_operator(),
// custom ruins via Solver::add_ruin_operator()
// ---------------------------------------------------------------------------

// What a custom operator gets to see: the score editor (the ONLY way it may
// mutate the solution), the precomputed nearby lists (empty when no
// search.nearby.distance is configured), and — for sequence solutions — the engine's
// live element index (element_list[e] / element_position[e] = where element e
// currently is; -1 = in no list. What nobody serves is in the solution's
// unassigned_list where it has one). The index is read-only for operators; the
// engine resynchronizes it automatically after a custom move (the editor
// records which lists were touched).
template <typename Solution>
struct OperatorContext {
    Editor<Solution>& editor;
    const Neighborhoods& nearby;
    const std::vector<int>& element_list;      // sequence shape only (empty for assignment)
    const std::vector<int>& element_position;  // sequence shape only (empty for assignment)
    // The solver's stop condition, for an operator that runs many evaluations
    // inside one move (a descent, a repair chain): the step loop only reads
    // the clock between moves, so such an operator asks this every few
    // hundred evaluations and returns early when it answers true. It reads
    // the wall clock, so it is not for the per-evaluation hot path. nullptr
    // when the engine provides no stop condition (tests driving operators by
    // hand).
    const std::function<bool()>* stop_requested = nullptr;
};

// A custom local-search move, registered with Solver::add_move_operator():
// an entry of the step's move table (move/move_table.hpp), drawn on its
// share of steps like every small move and every built-in strategy.
//
// Contract:
//  - apply() performs ONE random move through ctx.editor (never mutate the
//    solution directly), remembers whatever it needs to undo it, and reports
//    touched entity/element ids for the tabu acceptor. Return false
//    when no move is possible in the current state, without having changed
//    anything: a use case's move then hands the step to a small move (a
//    built-in strategy's step is skipped).
//  - The plan stays as complete as it was: as many entities have a value, and
//    every element is in one list. Only a move that is about leaving entities
//    out, where the use case scores that, says so in may_unassign(). For
//    elements that has no effect: one that is left out is in a list too, which
//    a use case that allows it has for them (SolutionTraits' unassigned_list).
//    A pinned entity keeps its value.
//  - undo_last() exactly reverts the last successful apply(), and reads no
//    score while it does. It is called at
//    most once per apply, before any other call.
//  - A move that knows its score without making it says so: previewed() gives
//    that score, the solution is then untouched, and the engine calls
//    apply_previewed() if it keeps the move and nothing if it does not.
//    Optional; BatchMove (move/custom/batch_move.hpp) does it for a move that
//    is a list of entities and their new values.
//  - outcome() is told how the move fared once the acceptor has ruled and the
//    move has been kept or taken back. Optional: only an operator that adapts
//    something of its own needs it (the built-in destroy-repair move forwards
//    it to the ruin operator it drew, so a ruin is credited when it is applied
//    as an ordinary move and not only when it is applied as a stagnation kick).
//  - What a move costs, for a move table that learns
//    (MoveSelectionSettings::adaptation), is what it does through the editor:
//    writes, score() and previews. Work done beside the editor is not counted.
//
// ScoreChecks::Full checks every step of a caller's move against this contract
// (move/custom/contract_check.hpp) and throws std::logic_error, by
// broken_contract(), at the first promise it does not keep. Without it the
// first steps of each move of a library are checked, and every write they make
// (kChecksWrites).
template <typename Solution>
class MoveOperator {
public:
    virtual ~MoveOperator() = default;
    virtual const char* name() const = 0;
    virtual bool apply(OperatorContext<Solution>& ctx, std::mt19937_64& rng,
                       std::vector<int>& entities) = 0;
    virtual void undo_last(OperatorContext<Solution>& ctx) = 0;
    virtual bool previewed(Score& /*score*/) const { return false; }
    virtual void apply_previewed(OperatorContext<Solution>& /*ctx*/) {}
    virtual bool may_unassign() const { return false; }  // assignment shape
    virtual void outcome(MoveOutcome /*outcome*/) {}
};

// For broken_contract(): an entity that had a value and an element that was in
// a list, with where each may go instead.
inline std::string left_entity_out(int entity) {
    return "entity " + std::to_string(entity) +
           " without a value (a MoveOperator or BatchMove that is about leaving some out says so "
           "in may_unassign())";
}
template <typename Solution>
std::string left_element_out(const Solution& solution, int element) {
    const int pool = unassigned_list_of<SolutionTraits<Solution>>(solution);
    return "element " + std::to_string(element) + " out of every list" +
           (pool < 0 ? "" : " (list " + std::to_string(pool) + " is for what is left out)");
}

// Whether a move that lists its changes (BatchMove, ListBatchMove) answers for
// the list before any of it is written: at every step of a move library's
// moves, under ScoreChecks::Full anywhere else.
template <typename Solution>
bool checks_proposals(const Editor<Solution>& editor) {
    return kChecksWrites || editor.score_checks() == ScoreChecks::Full;
}

// Sorts `ids` and returns one that is there twice, -1 when none is.
inline int sort_and_find_twice(std::vector<int>& ids) {
    std::sort(ids.begin(), ids.end());
    const auto twice = std::adjacent_find(ids.begin(), ids.end());
    return twice == ids.end() ? -1 : *twice;
}

// Refuses a weight no draw can use, by the name of the caller's move it is for.
inline void check_move_weight(const std::string& name, double weight) {
    if (std::isfinite(weight) && weight >= 0.0) return;
    throw std::invalid_argument("the weight of the move " + name +
                                " must be a finite number, 0 or more");
}

// A move of the caller with its weight, checked as it is added
// (add_move_operator of Solver and, in a move library, of LibraryMoves).
template <typename Solution>
struct AddedMove {
    AddedMove(std::unique_ptr<MoveOperator<Solution>> move, double its_weight)
        : op(std::move(move)), weight(its_weight) {
        if (!op) throw std::invalid_argument("add_move_operator needs a move");
        check_move_weight(op->name(), weight);
    }

    std::unique_ptr<MoveOperator<Solution>> op;
    double weight;
};

// A custom LNS ruin operator, registered with Solver::add_ruin_operator().
// It only CHOOSES which entities/elements to ruin — the engine performs the
// actual removal and the recreate (greedy, or a repair drawn from the repair
// pool: move/strategies/ruin_recreate/recreate/repair_pool.hpp), and adapts the operator's
// selection weight from the kick's outcome, exactly like the built-in random / related / worst
// ruins.
//
// Contract: return up to ruin_count distinct entity ids (assignment) or element ids
// (sequence), all currently assigned. Must NOT mutate the solution.
//
// select_ruin_set_of_mean() is the same choice when the caller gives an
// average size instead of a count (a paired ruin-and-recreate move sized with
// RuinSize::mean, move/strategies/ruin_recreate/ruin_recreate_move.hpp). The default draws
// a count uniformly from 1 to 2 * mean_count - 1 (2 * mean_count rounded to
// the nearest whole number, so the average is mean_count rounded to the
// nearest half; mean_count is first kept to the number of candidates, and
// the count to one less, so near that number the average falls below it) and
// calls select_ruin_set with it; a ruin with a size rule of its own
// overrides it (SisrRuin draws a number of strings from the mean, as its
// paper does).
template <typename Solution>
class RuinOperator {
public:
    virtual ~RuinOperator() = default;
    virtual const char* name() const = 0;
    virtual std::vector<int> select_ruin_set(OperatorContext<Solution>& ctx, int ruin_count,
                                             std::mt19937_64& rng) = 0;
    virtual std::vector<int> select_ruin_set_of_mean(OperatorContext<Solution>& ctx,
                                                     double mean_count, std::mt19937_64& rng);
};

// How many entities (assignment) or elements (sequence) a ruin may draw from.
template <typename Solution>
int ruin_candidate_count(OperatorContext<Solution>& ctx) {
    using Traits = SolutionTraits<Solution>;
    if constexpr (Traits::shape == Shape::Assignment) {
        return Traits::entity_count(ctx.editor.solution());
    } else {
        return Traits::element_count(ctx.editor.solution());
    }
}

template <typename Solution>
std::vector<int> RuinOperator<Solution>::select_ruin_set_of_mean(OperatorContext<Solution>& ctx,
                                                                 double mean_count,
                                                                 std::mt19937_64& rng) {
    const int n = ruin_candidate_count(ctx);
    if (n < 1) return {};
    // Kept to the candidates first, so that no cast below overflows.
    const double mean = std::clamp(mean_count, 1.0, static_cast<double>(n));
    const int widest = std::max(1, static_cast<int>(std::lround(2.0 * mean)) - 1);
    return select_ruin_set(ctx, clamp_ruin_count(1 + random_index(rng, widest), n), rng);
}

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_CUSTOM_OPERATORS_HPP
