// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_CUSTOM_CONTRACT_CHECK_HPP
#define OPTIMARU_MOVE_CUSTOM_CONTRACT_CHECK_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "optimaru/move/custom/operators.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/snapshot.hpp"
#include "optimaru/solution/solution_traits.hpp"

namespace optimaru {

// Which steps of a library's moves are checked without ScoreChecks::Full: the
// first ones of each move, until they have looked at a million variables, which
// is a few milliseconds of a solve whatever the size of its solution. Of each,
// so that one that is drawn once in a thousand steps gets as many as the one
// that is drawn in all the others. A library is native code in somebody's
// program, and most mistakes show within that. The same for its repairs.
class FirstLooks {
public:
    // Whether `solution` is looked at once more for the move, or the repair,
    // number `which`: its place in the move table, or among the repairs.
    template <typename Solution>
    bool look(std::size_t which, const Solution& solution) {
        using Traits = SolutionTraits<Solution>;
        if (which >= left_.size()) left_.resize(which + 1, 1000000);
        std::int64_t& left = left_[which];
        if (left <= 0) return false;
        if constexpr (Traits::shape == Shape::Assignment) {
            left -= 1 + Traits::entity_count(solution);
        } else {
            left -= 1 + Traits::element_count(solution);
        }
        return true;
    }

private:
    std::vector<std::int64_t> left_;  // variables, of each
};

// ---------------------------------------------------------------------------
// MoveContractCheck
// ---------------------------------------------------------------------------
// The part of a move's contract (MoveOperator, move/custom/operators.hpp) that
// the score does not show. ScoreChecks::Full compares the incremental score
// with a full recompute, and a move that drops an element, moves a pinned
// entity, changes the solution before it returns false or takes itself back
// inexactly leaves the two equal: on a solution that is no longer the one the
// search believes it has. That ends in a wrong answer or a crash far from the
// move. So does a write past the Editor, which the score would show only under
// Full, and only if it can still be read.
//
// So the step loop (Solver::run) shows this class the solution around a move of
// the caller, and the first broken promise throws std::logic_error with the
// move's name and what it did: every step under Full, and without it the first
// steps of each move of a library (FirstLooks). Each look copies or compares
// every variable.
template <typename Solution>
class MoveContractCheck {
    using Traits = SolutionTraits<Solution>;
    using Snapshot = SolutionSnapshot<Solution>;

public:
    explicit MoveContractCheck(Editor<Solution>& editor) : editor_(editor) {}

    // Just before apply(), with the editor tracking the lists it touches.
    // `entry`: the move's place in the move table; `library`: it is of a move
    // library.
    void before_apply(const MoveOperator<Solution>& move, std::size_t entry, bool library) {
        active_ = editor_.score_checks() == ScoreChecks::Full ||
                  (library && first_.look(entry, editor_.solution()));
        if (!active_) return;
        move_ = move.name();
        may_unassign_ = move.may_unassign();
        Snapshot::capture(before_, editor_.solution());
        assigns_before_ = editor_.assigns();
    }

    // After apply() and, when it found a move, previewed(): a move that found
    // none or only priced one has written nothing, any other has kept the
    // solution whole.
    void after_apply(bool applied, bool previewed) {
        if (!active_) return;
        if (!applied) {
            require_unchanged("returned false from apply() with the solution changed");
        } else if (previewed) {
            require_unchanged("previewed a score with the solution changed");
        } else {
            require_whole();
        }
    }

    // After apply_previewed(): the move made is the one that was priced.
    void after_apply_previewed(const Score& previewed) {
        if (!active_) return;
        require_whole();
        // The incremental score, as the preview's is, and not counted as work of the move.
        const Score made = editor_.objective().score();
        // The size of the costs is asked only when they seem to differ: this check also runs
        // without ScoreChecks::Full, where the editor does not keep it.
        if (!editor_.agree(previewed, made) &&
            !scores_agree(previewed, made, editor_.objective().soft_magnitude())) {
            broken("previewed the score " + previewed.str() + " and made a move that scores " +
                   made.str());
        }
    }

    // After undo_last(): the solution is the one before apply().
    void after_undo() {
        if (active_) require_unchanged("did not restore the solution in undo_last()");
    }

private:
    [[noreturn]] void broken(const std::string& what) const { broken_contract(move_, what); }

    void require_unchanged(const char* what) const {
        const Solution& solution = editor_.solution();
        if constexpr (Traits::shape == Shape::Assignment) {
            for (int e = 0; e < static_cast<int>(before_.variables.size()); ++e) {
                const int was = before_.variables[static_cast<std::size_t>(e)];
                const int is = Traits::value_of(solution, e);
                if (is != was) {
                    broken(std::string(what) + " (entity " + std::to_string(e) + " held value " +
                           std::to_string(was) + " and now holds " + std::to_string(is) + ")");
                }
            }
        } else {
            for (int l = 0; l < static_cast<int>(before_.lists.size()); ++l) {
                if (!Snapshot::same_list(solution, before_, l)) {
                    broken(std::string(what) + " (list " + std::to_string(l) + " differs)");
                }
            }
        }
    }

    // The editor knows of what has changed; as much is placed as was, each
    // element once; what is pinned has not moved.
    void require_whole() {
        const Solution& solution = editor_.solution();
        if constexpr (Traits::shape == Shape::Assignment) {
            std::uint64_t changed = 0;
            int placed = 0;     // how many more than before
            int left_out = -1;  // one that had a value and has none
            for (int e = 0; e < static_cast<int>(before_.variables.size()); ++e) {
                const int was = before_.variables[static_cast<std::size_t>(e)];
                const int is = Traits::value_of(solution, e);
                if (is == was) continue;
                ++changed;
                if (entity_is_pinned<Traits>(solution, e)) {
                    broken("moved the pinned entity " + std::to_string(e));
                }
                placed += (is >= 0) - (was >= 0);
                if (is < 0) left_out = e;
            }
            // It has no record of the entities, but one of how much was written.
            const std::uint64_t writes = editor_.assigns() - assigns_before_;
            if (changed > writes) {
                broken("wrote to the solution without ctx.editor (entities changed: " +
                       std::to_string(changed) + ", writes through it: " + std::to_string(writes) +
                       ")");
            }
            if (placed < 0 && !may_unassign_) broken("left " + left_entity_out(left_out));
        } else {
            const std::vector<int>& touched = editor_.touched_lists();
            for (int l = 0; l < Traits::list_count(solution); ++l) {
                if (std::find(touched.begin(), touched.end(), l) == touched.end() &&
                    !Snapshot::same_list(solution, before_, l)) {
                    broken("wrote to list " + std::to_string(l) +
                           " without ctx.editor (a move that writes to a list itself does so "
                           "between begin_list_edit() and end_list_edit())");
                }
            }
            const int elements = Traits::element_count(solution);
            places_.assign(static_cast<std::size_t>(elements), 0);
            for (int l = 0; l < Traits::list_count(solution); ++l) {
                for (int p = 0; p < Traits::list_size(solution, l); ++p) {
                    const int x = Traits::element_at(solution, l, p);
                    if (x < 0 || x >= elements) {
                        broken("put " + no_such("element", x, elements) + " in list " +
                               std::to_string(l));
                    }
                    if (++places_[static_cast<std::size_t>(x)] > 1) {
                        broken("put element " + std::to_string(x) + " in two places");
                    }
                }
            }
            for (const std::vector<int>& list : before_.lists) {
                for (int x : list) {
                    if (places_[static_cast<std::size_t>(x)] == 0) {
                        broken("left " + left_element_out(solution, x));
                    }
                }
            }
        }
    }

    Editor<Solution>& editor_;
    FirstLooks first_;
    bool active_ = false;  // this step is checked
    std::string move_;
    bool may_unassign_ = false;
    Snapshot before_;
    std::uint64_t assigns_before_ = 0;
    std::vector<int> places_;  // sequence shape: element -> how many places hold it
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_CUSTOM_CONTRACT_CHECK_HPP
