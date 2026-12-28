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
// Not select/schemes.hpp: it includes settings.hpp, which includes scheme.hpp back.
#include "optimaru/select/scheme.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/count.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// What a custom operator sees: the score editor (the ONLY way to change the solution), the nearby
// lists (empty without a configured distance), and, for sequence solutions, where each element is
// now (element_list[e], element_position[e]; -1 = in no list). The index is read-only; the engine
// updates it after the move.
template <typename Solution>
struct OperatorContext {
    Editor<Solution>& editor;
    const Neighborhoods& nearby;
    const std::vector<int>& element_list;      // sequence shape only (empty for assignment)
    const std::vector<int>& element_position;  // sequence shape only (empty for assignment)
    // The solver's stop condition. An operator that runs many evaluations in one move asks it every
    // few hundred and returns early when it is true: the step loop reads the clock only between
    // moves. It reads the wall clock, so do not ask it per evaluation. nullptr when there is none
    // (tests).
    const std::function<bool()>* stop_requested = nullptr;
};

// A custom local-search move, registered with Solver::add_move_operator().
//
// Contract:
//  - apply() makes ONE random move through ctx.editor, remembers what it needs to undo it, and
//    reports the touched entity/element ids for the tabu acceptor. When no move is possible it
//    returns false and has changed nothing.
//  - As many entities have a value as before, and every element is in one list. Only a move about
//    leaving entities out says so in may_unassign(); elements left out go to the solution's
//    unassigned list. Pinned entities keep their value.
//  - undo_last() exactly reverts the last successful apply() and reads no score. It is called at
//    most once per apply, before any other call.
//  - Optional: a move that knows its score without being made returns it from previewed(), with the
//    solution untouched. The engine then calls apply_previewed() if it keeps the move and nothing
//    if it does not. BatchMove (move/custom/batch_move.hpp) does this.
//  - Optional: outcome() is told how the move fared, for an operator that adapts something of its
//    own.
//  - For a move table that learns (MoveSelectionSettings::adaptation) a move costs what it does
//    through the editor; other work is not counted.
//
// ScoreChecks::Full checks every step against this contract and throws std::logic_error at the
// first broken promise (move/custom/contract_check.hpp). Without it only the first steps of a
// library's moves are checked.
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

// Texts for broken_contract(), with where an entity or element may go instead.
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

// Whether a move that lists its changes (BatchMove, ListBatchMove) is checked before anything is
// written: always in a move library, else under ScoreChecks::Full.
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

// A caller's move with its weight, checked as it is added.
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

// A custom ruin, registered with Solver::add_ruin_operator(). It only CHOOSES what to ruin; the
// engine removes and repairs it, and adapts the operator's selection weight from the outcome.
//
// Contract: return up to ruin_count distinct entity ids (assignment) or element ids (sequence), all
// currently assigned. Must NOT change the solution.
//
// select_ruin_set_of_mean() is the same for an average size (RuinSize::mean). The default draws a
// count uniformly from 1 to 2 * mean_count - 1, below the number of candidates; a ruin with a size
// rule of its own overrides it (SisrRuin).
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
