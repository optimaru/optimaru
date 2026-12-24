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
// move is written back: name the lists that change and no others. A step so
// costs what the named lists are long, however little of them changes: for a
// small change to long lists, a MoveOperator that writes only the positions that
// change (Editor::insert, remove, reverse) is the faster one.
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
        if (checks_proposals(ctx.editor)) require_contract(solution);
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
            held_.clear();
            append_list(solution, change.list, held_);
            editor.begin_list_edit(change.list);
            for (int p = static_cast<int>(held_.size()) - 1; p >= 0; --p) {
                Traits::remove_element(solution, change.list, p);
            }
            int end = 0;
            for (int element : change.elements) {
                Traits::insert_element(solution, change.list, end++, element);
            }
            editor.end_list_edit(change.list);
            change.elements.swap(held_);
        }
    }
    static void append_list(const Solution& solution, int list, std::vector<int>& elements) {
        for (int p = 0; p < Traits::list_size(solution, list); ++p) {
            elements.push_back(Traits::element_at(solution, list, p));
        }
    }

    // checks_proposals(): what propose() promises of the changes it lists.
    void require_contract(const Solution& solution) {
        const int lists = Traits::list_count(solution);
        named_.clear();
        held_.clear();   // what the lists hold now
        holds_.clear();  // and afterwards
        for (const ListChange& change : changes_) {
            if (change.list < 0 || change.list >= lists) {
                broken(no_such("list", change.list, lists));
            }
            named_.push_back(change.list);
            append_list(solution, change.list, held_);
            holds_.insert(holds_.end(), change.elements.begin(), change.elements.end());
        }
        int twice = sort_and_find_twice(named_);
        if (twice >= 0) broken("list " + std::to_string(twice) + " twice");
        std::sort(held_.begin(), held_.end());
        twice = sort_and_find_twice(holds_);
        if (twice < 0 && holds_ == held_) return;

        // It does not keep its promise: the first element that shows it.
        const int elements = Traits::element_count(solution);
        for (int element : holds_) {
            if (element < 0 || element >= elements) broken(no_such("element", element, elements));
            const std::string its_name = "element " + std::to_string(element);
            if (element == twice) broken(its_name + " in two places");
            if (!std::binary_search(held_.begin(), held_.end(), element)) {
                broken(its_name + " and not " + holder_of(solution, element) +
                       " (a move names every list that changes)");
            }
        }
        for (int element : held_) {
            if (!std::binary_search(holds_.begin(), holds_.end(), element)) {
                broken("to leave " + left_element_out(solution, element));
            }
        }
    }
    static std::string holder_of(const Solution& solution, int element) {
        for (int l = 0; l < Traits::list_count(solution); ++l) {
            for (int p = 0; p < Traits::list_size(solution, l); ++p) {
                if (Traits::element_at(solution, l, p) == element) {
                    return "list " + std::to_string(l) + ", which holds it";
                }
            }
        }
        return "a list that holds it, since none does";
    }
    [[noreturn]] void broken(const std::string& what) const {
        broken_contract(this->name(), "proposed " + what);
    }

    std::vector<ListChange> changes_;  // what to write; once written, what was there
    // Kept between calls for their memory.
    std::vector<int> held_, holds_, named_;
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_CUSTOM_LIST_BATCH_MOVE_HPP
