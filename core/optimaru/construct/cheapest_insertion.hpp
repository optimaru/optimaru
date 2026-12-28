// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_CONSTRUCT_CHEAPEST_INSERTION_HPP
#define OPTIMARU_CONSTRUCT_CHEAPEST_INSERTION_HPP

#include <vector>

#include "optimaru/construct/initialization_order.hpp"
#include "optimaru/construct/placement.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/settings.hpp"

namespace optimaru {

// The list a construction puts nothing into by choice: the pool the traits
// name (SolutionTraits<S>::unassigned_list), else Settings::unassigned_list
// through config.solve, else -1. The built-in construction and a repair that
// runs as one (construction_extension.hpp) both ask here. The search's own
// repairs go by Settings::unassigned_list alone: a use case that names its pool
// only in its traits lets the search weigh leaving an element out.
template <typename Solution>
int construction_pool(const Solution& solution, const ConstructionSettings& config) {
    const int pool = optimaru::unassigned_list_of<SolutionTraits<Solution>>(solution);
    if (pool >= 0) return pool;
    return config.solve != nullptr ? config.solve->unassigned_list : -1;
}

// ---------------------------------------------------------------------------
// Cheapest insertion (sequence shape)
// ---------------------------------------------------------------------------
// Insert every element in no list, in initialization order, at the (list,
// position) with the best score at that point. When config.stop_requested is
// set and answers true (asked before each element), the rest go without a
// scan: into the unassigned list when there is one (construction_pool), else
// to the ends of the lists in turn. The solver sets it only for the
// construction portfolio (construction_extension.hpp); a solve without one
// runs this to the end.

template <typename Solution>
void cheapest_insertion(Editor<Solution>& editor, const ConstructionSettings& config) {
    using Traits = SolutionTraits<Solution>;
    static_assert(Traits::shape == Shape::Sequence, "cheapest_insertion builds lists");
    Solution& solution = editor.solution();
    const int list_count = Traits::list_count(solution);
    const int element_count = Traits::element_count(solution);
    if (list_count == 0) return;
    std::vector<char> assigned(element_count, 0);
    for (int l = 0; l < list_count; ++l) {
        for (int p = 0; p < Traits::list_size(solution, l); ++p) {
            assigned[Traits::element_at(solution, l, p)] = 1;
        }
    }
    std::vector<int> unassigned;
    for (int e = 0; e < element_count; ++e) {
        if (!assigned[e]) unassigned.push_back(e);
    }
    const std::vector<int> order = optimaru::initialization_order(unassigned, config.difficulty);
    std::size_t next = 0;
    for (; next < order.size(); ++next) {
        if (config.stop_requested && config.stop_requested()) break;
        optimaru::place_cheapest_insertion_full_scan(editor, order[next]);
    }
    if (next == order.size()) return;  // not told to stop: the default path ends here
    const int pool = optimaru::construction_pool(solution, config);
    // Every traits pool is one of the lists (vehicle routing, pickup and
    // delivery, food packaging: asserted in their tests); a pool out of range
    // is a broken trait, and the tail then goes round the lists like a solve
    // without a pool rather than writing out of bounds. A sequence use case
    // whose elements are linked (pairs, precedence, a fixed list) must name its
    // pool in its traits, or a stopped construction may split them.
    const bool has_pool = pool >= 0 && pool < list_count;
    for (std::size_t k = next; k < order.size(); ++k) {
        const int list =
                has_pool ? pool
                         : static_cast<int>((k - next) % static_cast<std::size_t>(list_count));
        editor.insert(list, Traits::list_size(solution, list), order[k]);
    }
}

}  // namespace optimaru

#endif  // OPTIMARU_CONSTRUCT_CHEAPEST_INSERTION_HPP
