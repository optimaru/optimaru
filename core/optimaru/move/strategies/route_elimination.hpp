// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_ROUTE_ELIMINATION_HPP
#define OPTIMARU_MOVE_STRATEGIES_ROUTE_ELIMINATION_HPP

#include <algorithm>
#include <cstddef>
#include <random>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair.hpp"
#include "optimaru/solution/snapshot.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// Route elimination (sequence shape only): empties the smallest non-empty list into the others as
// one move. Relocations cannot do it one by one, because each adds a detour elsewhere and the gain
// (the list's two depot legs) comes only with the last element.
//
// It is the route ruin with a repair that may not use the list it just emptied; otherwise
// everything would go straight back.
template <typename Solution>
class RouteElimination final : public MoveOperator<Solution> {
    using Traits = SolutionTraits<Solution>;

public:
    RouteElimination(ElementIndex<Solution>& index, GreedyRepair<Solution>& repair, int max_size)
        : index_(index), repair_(repair), max_size_(max_size) {}

    const char* name() const override { return "routeElimination"; }

    bool apply(OperatorContext<Solution>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        if constexpr (Traits::shape != Shape::Sequence) {
            (void)ctx;
            (void)rng;
            (void)entities;
            return false;
        } else {
            Editor<Solution>& editor = ctx.editor;
            Solution& solution = editor.solution();
            const int list_count = Traits::list_count(solution);
            if (list_count < 2) return false;

            // The smallest non-empty list, if it is small enough to be worth trying. The repair's
            // excluded list (an unassigned pool) is neither the target nor a destination.
            const int excluded = repair_.excluded_list();
            int target = -1;
            int smallest = max_size_ + 1;
            int others = 0;
            for (int l = 0; l < list_count; ++l) {
                if (l == excluded) continue;
                ++others;
                const int size = Traits::list_size(solution, l);
                if (size > 0 && size < smallest) {
                    smallest = size;
                    target = l;
                }
            }
            if (target < 0 || others < 2) return false;

            SolutionSnapshot<Solution>::capture(before_, solution);
            displaced_.clear();
            displaced_.reserve(static_cast<std::size_t>(smallest));
            while (Traits::list_size(solution, target) > 0) {
                displaced_.push_back(index_.remove_at(editor, target, 0));
            }

            // One at a time, in random order, anywhere but the emptied list.
            random_shuffle(displaced_.begin(), displaced_.end(), rng);
            for (int element : displaced_) {
                repair_.insert_cheapest(editor, element, rng, /*exclude_list=*/target,
                                        repair_.excluded_list());
            }

            entities = displaced_;
            return true;
        }
    }

    void undo_last(OperatorContext<Solution>& ctx) override {
        if constexpr (Traits::shape != Shape::Sequence) {
            (void)ctx;
        } else {
            // The elements went to any of the other lists, so restore everything. The snapshot
            // bypasses the editor's list hooks, so the index has to be rebuilt.
            SolutionSnapshot<Solution>::restore(ctx.editor, before_);
            index_.build(ctx.editor.solution());
        }
    }

private:
    ElementIndex<Solution>& index_;
    GreedyRepair<Solution>& repair_;
    int max_size_;
    SolutionSnapshot<Solution> before_;
    std::vector<int> displaced_;
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_ROUTE_ELIMINATION_HPP
