// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SOLUTION_EDITOR_HPP
#define OPTIMARU_SOLUTION_EDITOR_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/calculation/objective.hpp"

namespace optimaru {

// Whether what is compiled here checks the writes of its moves: Editor then
// refuses one out of range before anything is written, and a move that lists
// its changes (BatchMove, ListBatchMove) answers for the list at every step, so
// that a wrong index ends the solve with a message and not the process. A move
// library is built with it (optimaru.moves.compile_flags); the engine is not,
// so its own moves pay nothing for it. The two are different classes under one
// name, which a library's hidden visibility keeps apart. A program sets it for
// all of its files or for none.
#if defined(OPTIMARU_CHECK_WRITES)
inline constexpr bool kChecksWrites = true;
#else
inline constexpr bool kChecksWrites = false;
#endif

// Ends a solve whose moves are checked: the caller's move `name` (or its
// repair: `kind`) did what none may (MoveOperator, move/custom/operators.hpp),
// `what`.
[[noreturn]] inline void broken_contract(const std::string& name, const std::string& what,
                                         const char* kind = "move") {
    throw std::logic_error(std::string("the ") + kind + " " + name + " broke its contract: it " +
                           what);
}
// An index that is none, for `what`: "value 3 of 3 (numbered from 0)".
inline std::string no_such(const char* what, int index, int count) {
    return std::string(what) + " " + std::to_string(index) + " of " + std::to_string(count) +
           " (numbered from 0)";
}

// ---------------------------------------------------------------------------
// Editor
// ---------------------------------------------------------------------------
// The one way the engine (and tests) change a solution. It pairs the solution
// with its Objective and brackets every write as
//
//   objective.before_*  ->  write  ->  objective.after_*
//
// so the objective retracts a contribution while the OLD value is still in
// place and adds it back once the NEW one is. Nothing else ever writes a
// decision variable directly.
template <typename Solution>
class Editor {
    using Traits = SolutionTraits<Solution>;

public:
    Editor(Solution& solution, Objective<Solution>& objective,
           ScoreChecks score_checks = ScoreChecks::Off)
        : solution_(solution), objective_(objective), mode_(score_checks) {
        rebuild();
    }

    // Rebuild everything the objective computes from the decision variables.
    void rebuild() {
        objective_.rebuild(solution_);
        if (mode_ == ScoreChecks::Full) {
            magnitude_ = std::max(magnitude_, objective_.soft_magnitude());
        }
    }

    // --- assignment shape ---

    // `value` -1 unassigns.
    void assign(int entity_index, int value) {
        if constexpr (kChecksWrites) check_assign(entity_index, value);
        ++assigns_;
        objective_.before_assign(entity_index);
        Traits::assign(solution_, entity_index, value);
        objective_.after_assign(entity_index);
    }

    void begin_batch() { objective_.begin_batch(); }
    void end_batch() { objective_.end_batch(); }
    void begin_trial() { objective_.begin_trial(); }
    void begin_rollback() { objective_.begin_rollback(); }
    void end_trial(bool accepted) { objective_.end_trial(accepted); }

    // --- sequence shape ---

    int remove(int list_index, int position) {
        if constexpr (kChecksWrites) check_position(list_index, position, 0);
        open_list(list_index);
        int element = Traits::remove_element(solution_, list_index, position);
        close_list(list_index);
        return element;
    }

    void insert(int list_index, int position, int element) {
        if constexpr (kChecksWrites) {
            check_position(list_index, position, 1);
            check_element(element);
        }
        open_list(list_index);
        Traits::insert_element(solution_, list_index, position, element);
        close_list(list_index);
    }

    // `last` included; `first` - 1 there is an empty segment, as of a list
    // without elements.
    void reverse(int list_index, int first, int last) {
        if constexpr (kChecksWrites) {
            const bool empty = last == first - 1;
            check_position(list_index, first, empty ? 1 : 0);
            if (!empty) check_position(list_index, last, 0);
        }
        open_list(list_index);
        Traits::reverse_segment(solution_, list_index, first, last);
        close_list(list_index);
    }

    // Composite list mutations (e.g. a tail swap rebuilt in place) may bracket
    // their own Traits writes with this pair, so the objective still sees one
    // coherent change per list.
    void begin_list_edit(int list_index) {
        if constexpr (kChecksWrites) check_list(list_index);
        open_list(list_index);
    }
    void end_list_edit(int list_index) {
        // Those writes did not pass through here: what they left is looked at
        // before the objective reads it.
        if constexpr (kChecksWrites) {
            check_list(list_index);
            for (int p = 0; p < Traits::list_size(solution_, list_index); ++p) {
                check_element(Traits::element_at(solution_, list_index, p));
            }
        }
        close_list(list_index);
    }

    // --- touched-list tracking ---
    // While enabled, every list mutation records its list index; the engine
    // uses this to resynchronize its element index after a custom move
    // operator ran (custom operators don't know about the engine's index).
    void track_touched_lists() {
        track_touched_ = true;
        touched_lists_.clear();
    }
    void untrack_touched_lists() { track_touched_ = false; }
    const std::vector<int>& touched_lists() const { return touched_lists_; }

    // --- scoring ---

    Score score() {
        ++work_;
        Score incremental = objective_.score();
        if (mode_ == ScoreChecks::Full) {
            rebuild();
            Score full = objective_.score();
            if (!agree(incremental, full)) {
                throw ScoreMismatchError(
                        incremental, full,
                        writer_ == nullptr ? "" : std::string(writer_kind_) + " " + writer_);
            }
        }
        return incremental;
    }

    // scores_agree() for this editor's solution, under ScoreChecks::Full. A
    // change starts from the sums of the solution before it, so the largest
    // contributions seen so far count.
    bool agree(const Score& incremental, const Score& full) const {
        return scores_agree(incremental, full, magnitude_);
    }

    // How much has been done through this editor: one for every write to the
    // solution, every score asked and every preview (count_work). A count,
    // not a time, so it is the same on every run of a seed; the move selector
    // reads what a move cost from it.
    std::uint64_t work() const { return assigns_ + work_; }
    // Of these, the entities assigned.
    std::uint64_t assigns() const { return assigns_; }
    void count_work(std::uint64_t amount = 1) { work_ += amount; }

    Solution& solution() { return solution_; }
    Objective<Solution>& objective() { return objective_; }
    ScoreChecks score_checks() const { return mode_; }

    // The caller's move (or repair) that writes from here on, nullptr when it
    // is done: a write out of range (kChecksWrites) and a score that does not
    // agree with the solution (ScoreChecks::Full) are told with its name.
    void written_by(const char* name, const char* kind = "move") {
        writer_ = name;
        writer_kind_ = kind;
    }

private:
    void open_list(int list_index) {
        ++work_;
        objective_.before_list_edit(list_index);
    }
    void close_list(int list_index) {
        objective_.after_list_edit(list_index);
        if (track_touched_) touched_lists_.push_back(list_index);
    }

    // kChecksWrites only.
    void check_index(const char* what, int index, int count, int first = 0) const {
        if (index >= first && index < count) return;
        broken_contract(writer_ == nullptr ? "(built in)" : writer_,
                        "wrote " + no_such(what, index, count), writer_kind_);
    }
    void check_assign(int entity_index, int value) const {
        check_index("entity", entity_index, Traits::entity_count(solution_));
        check_index("value", value, Traits::value_count(solution_), -1);
    }
    void check_list(int list_index) const {
        check_index("list", list_index, Traits::list_count(solution_));
    }
    void check_element(int element) const {
        check_index("element", element, Traits::element_count(solution_));
    }
    // `past` 1: also the place after the last element.
    void check_position(int list_index, int position, int past) const {
        check_list(list_index);
        check_index("position", position, Traits::list_size(solution_, list_index) + past);
    }

    Solution& solution_;
    Objective<Solution>& objective_;
    ScoreChecks mode_;
    double magnitude_ = 0.0;  // the largest Objective::soft_magnitude() seen; never lowered
    bool track_touched_ = false;
    const char* writer_ = nullptr;
    const char* writer_kind_ = "move";
    std::uint64_t assigns_ = 0;
    std::uint64_t work_ = 0;  // everything else that counts as work
    std::vector<int> touched_lists_;
};

}  // namespace optimaru

#endif  // OPTIMARU_SOLUTION_EDITOR_HPP
