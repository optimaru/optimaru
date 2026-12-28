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

// The list a construction leaves empty: the pool the traits name
// (SolutionTraits<S>::unassigned_list), else Settings::unassigned_list through config.solve, else
// -1. The search's own repairs read Settings::unassigned_list only, so a use case that names its
// pool only in its traits lets the search weigh leaving an element out.
template <typename Solution>
int construction_pool(const Solution& solution, const ConstructionSettings& config) {
    const int pool = optimaru::unassigned_list_of<SolutionTraits<Solution>>(solution);
    if (pool >= 0) return pool;
    return config.solve != nullptr ? config.solve->unassigned_list : -1;
}

// Cheapest insertion (sequence shape): inserts every element that is in no list, in initialization
// order, at the (list, position) with the best score at that point. Once config.stop_requested
// answers true, the rest go without a scan: into the unassigned list when there is one, else to the
// ends of the lists in turn.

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
    // A pool out of range is a broken trait: treat it as none. A use case whose elements are linked
    // (pairs, a fixed list) must name its pool in its traits, or a stopped construction may split
    // them.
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
