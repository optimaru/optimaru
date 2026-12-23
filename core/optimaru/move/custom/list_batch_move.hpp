// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_CUSTOM_LIST_BATCH_MOVE_HPP
#define OPTIMARU_MOVE_CUSTOM_LIST_BATCH_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <random>
#include <string>
#include <vector>

#include "optimaru/move/custom/operators.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/solution_traits.hpp"

namespace optimaru {

// A list and what it holds after a move, in order.
struct ListChange {
    int list;
    std::vector<int> elements;
};

// ---------------------------------------------------------------------------
// ListBatchMove (sequence shape)
// ---------------------------------------------------------------------------
// A custom move that is a few lists and what they hold afterwards: reverse a
// route, exchange the ends of two, share one out over the others. The subclass
// only says which, in propose(); writing, scoring and undoing are done here.
// What BatchMove (move/custom/batch_move.hpp) is for the assignment shape.
//
//     class ReverseRoute final : public optimaru::ListBatchMove<Plan> {
//         const char* name() const override { return "reverseRoute"; }
//         bool propose(const Plan& plan, std::mt19937_64& rng,
//                      std::vector<optimaru::ListChange>& changes) override;
//     };
//
// Each list it names is written whole, one after the other, and a rejected
// move is written back: name the lists that change and no others.
template <typename Solution>
class ListBatchMove : public MoveOperator<Solution> {
    using Traits = SolutionTraits<Solution>;
    static_assert(Traits::shape == Shape::Sequence,
                  "ListBatchMove is a move for list solutions: BatchMove is the one for entities "
                  "that take values");

public:
    // One random move: append the lists it changes to `changes` (empty on
    // entry), each list at most once, with everything it holds afterwards.
    // Together the lists hold what they held before. False, or no change at
    // all, when no move is possible.
    virtual bool propose(const Solution& solution, std::mt19937_64& rng,
                         std::vector<ListChange>& changes) = 0;

    bool apply(OperatorContext<Solution>& ctx, std::mt19937_64& rng,
               std::vector<int>& elements) final {
        const Solution& solution = ctx.editor.solution();
        changes_.clear();
        if (!propose(solution, rng, changes_) || changes_.empty()) return false;
        if (ctx.editor.checks_writes()) require_contract(solution);
        for (const ListChange& change : changes_) report_moved(solution, change, elements);
        exchange(ctx.editor);
        return true;
    }
    void undo_last(OperatorContext<Solution>& ctx) final { exchange(ctx.editor); }

private:
    // The elements the move touches in this list, for the tabu acceptor: what
    // it holds, before and after, between the part of its start and the part
    // of its end that stay as they are. One that stays in the list is named
    // twice, which the acceptor does not mind.
    static void report_moved(const Solution& solution, const ListChange& change,
                             std::vector<int>& elements) {
        const std::vector<int>& now = change.elements;
        const int size = static_cast<int>(now.size());
        const int size_before = Traits::list_size(solution, change.list);
        const int shorter = std::min(size, size_before);
        const auto stays = [&](int p, int p_before) {
            return now[static_cast<std::size_t>(p)] ==
                   Traits::element_at(solution, change.list, p_before);
        };
        int first = 0;
        while (first < shorter && stays(first, first)) ++first;
        int tail = 0;
        while (tail < shorter - first && stays(size - 1 - tail, size_before - 1 - tail)) ++tail;
        elements.insert(elements.end(), now.begin() + first, now.end() - tail);
        for (int p = first; p < size_before - tail; ++p) {
            elements.push_back(Traits::element_at(solution, change.list, p));
        }
    }

    // Writes every change and keeps in it what the list held, so that the same
    // call takes the move back.
    void exchange(Editor<Solution>& editor) {
        Solution& solution = editor.solution();
        for (ListChange& change : changes_) {
            const int size = Traits::list_size(solution, change.list);
            held_.resize(static_cast<std::size_t>(size));
            for (int p = 0; p < size; ++p) {
                held_[static_cast<std::size_t>(p)] = Traits::element_at(solution, change.list, p);
            }
            editor.begin_list_edit(change.list);
            for (int p = size - 1; p >= 0; --p) Traits::remove_element(solution, change.list, p);
            int end = 0;
            for (int element : change.elements) {
                Traits::insert_element(solution, change.list, end++, element);
            }
            editor.end_list_edit(change.list);
            change.elements.swap(held_);
        }
    }

    // Editor::checks_writes(): what propose() promises of the changes it lists. That
    // no element is lost or doubled is checked with the rest of a move's
    // contract (move/custom/contract_check.hpp), once the lists are written.
    void require_contract(const Solution& solution) const {
        const int lists = Traits::list_count(solution);
        const int elements = Traits::element_count(solution);
        for (auto change = changes_.begin(); change != changes_.end(); ++change) {
            const std::string list = "list " + std::to_string(change->list);
            if (change->list < 0 || change->list >= lists) {
                broken_contract(this->name(), "proposed " + list + " of " + std::to_string(lists));
            }
            if (std::any_of(changes_.begin(), change, [&](const ListChange& earlier) {
                    return earlier.list == change->list;
                })) {
                broken_contract(this->name(), "proposed " + list + " twice");
            }
            for (int element : change->elements) {
                if (element >= 0 && element < elements) continue;
                broken_contract(this->name(), "proposed element " + std::to_string(element) +
                                                      " of " + std::to_string(elements) + " for " +
                                                      list);
            }
        }
    }

    std::vector<ListChange> changes_;  // what to write; once written, what was there
    std::vector<int> held_;            // exchange() only
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_CUSTOM_LIST_BATCH_MOVE_HPP
