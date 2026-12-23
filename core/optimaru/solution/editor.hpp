// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SOLUTION_EDITOR_HPP
#define OPTIMARU_SOLUTION_EDITOR_HPP

#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/calculation/objective.hpp"

namespace optimaru {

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
//
// While checks_writes() is on, a write out of range throws std::out_of_range
// before anything is written, so a move of the caller's that computes a wrong
// index ends the solve with a message and not the process. It is on under
// ScoreChecks::Full, and for the first steps of a move library's moves
// (move/custom/contract_check.hpp).
template <typename Solution>
class Editor {
    using Traits = SolutionTraits<Solution>;

public:
    Editor(Solution& solution, Objective<Solution>& objective,
           ScoreChecks score_checks = ScoreChecks::Off)
        : solution_(solution),
          objective_(objective),
          mode_(score_checks),
          checks_writes_(score_checks == ScoreChecks::Full) {
        rebuild();
    }

    // Rebuild everything the objective computes from the decision variables.
    void rebuild() { objective_.rebuild(solution_); }

    // --- assignment shape ---

    // `value` -1 unassigns.
    void assign(int entity_index, int value) {
        if (checks_writes_) check_assign(entity_index, value);
        ++work_;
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
        if (checks_writes_) check_position(list_index, position, 0);
        begin_list_edit(list_index);
        int element = Traits::remove_element(solution_, list_index, position);
        end_list_edit(list_index);
        return element;
    }

    void insert(int list_index, int position, int element) {
        if (checks_writes_) {
            check_position(list_index, position, 1);
            check_index("element", element, Traits::element_count(solution_));
        }
        begin_list_edit(list_index);
        Traits::insert_element(solution_, list_index, position, element);
        end_list_edit(list_index);
    }

    void reverse(int list_index, int first, int last) {
        if (checks_writes_) {
            check_position(list_index, first, 0);
            check_position(list_index, last, 0);
        }
        begin_list_edit(list_index);
        Traits::reverse_segment(solution_, list_index, first, last);
        end_list_edit(list_index);
    }

    // Composite list mutations (e.g. a tail swap rebuilt in place) may bracket
    // their own Traits writes with this pair, so the objective still sees one
    // coherent change per list.
    void begin_list_edit(int list_index) {
        if (checks_writes_) {
            check_index("list", list_index, Traits::list_count(solution_));
        }
        ++work_;
        objective_.before_list_edit(list_index);
    }
    void end_list_edit(int list_index) {
        objective_.after_list_edit(list_index);
        record_touched(list_index);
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
            if (!scores_agree(incremental, full)) throw ScoreMismatchError(incremental, full);
        }
        return incremental;
    }

    // How much has been done through this editor: one for every write to the
    // solution, every score asked and every preview (count_work). A count,
    // not a time, so it is the same on every run of a seed; the move selector
    // reads what a move cost from it.
    std::uint64_t work() const { return work_; }
    void count_work(std::uint64_t amount = 1) { work_ += amount; }

    Solution& solution() { return solution_; }
    Objective<Solution>& objective() { return objective_; }
    ScoreChecks score_checks() const { return mode_; }
    bool checks_writes() const { return checks_writes_; }
    void check_writes(bool on) { checks_writes_ = on || mode_ == ScoreChecks::Full; }

private:
    void record_touched(int list_index) {
        if (track_touched_) touched_lists_.push_back(list_index);
    }

    // checks_writes() only.
    static void check_index(const char* what, int index, int count, int first = 0) {
        if (index >= first && index < count) return;
        throw std::out_of_range(std::string("a move wrote ") + what + " " + std::to_string(index) +
                                " of " + std::to_string(count));
    }
    void check_assign(int entity_index, int value) const {
        check_index("entity", entity_index, Traits::entity_count(solution_));
        check_index("value", value, Traits::value_count(solution_), -1);
    }
    // `past` 1: also the place after the last element.
    void check_position(int list_index, int position, int past) const {
        check_index("list", list_index, Traits::list_count(solution_));
        check_index("position", position, Traits::list_size(solution_, list_index) + past);
    }

    Solution& solution_;
    Objective<Solution>& objective_;
    ScoreChecks mode_;
    bool checks_writes_;
    bool track_touched_ = false;
    std::uint64_t work_ = 0;
    std::vector<int> touched_lists_;
};

}  // namespace optimaru

#endif  // OPTIMARU_SOLUTION_EDITOR_HPP
