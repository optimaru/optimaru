// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_CONSTRUCT_CHEAPEST_INSERTION_HPP
#define OPTIMARU_CONSTRUCT_CHEAPEST_INSERTION_HPP

#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/construct/initialization_order.hpp"
#include "optimaru/insert/placement.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/settings.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// Cheapest insertion (sequence shape)
// ---------------------------------------------------------------------------
// Insert every element in no list, in initialization order, at the (list,
// position) with the best score at that point. When config.stop_requested is
// set and answers true (asked before each element), the rest go without a
// scan: into the unassigned list when there is one (the traits'
// SolutionTraits<S>::unassigned_list, else Settings::unassigned_list through
// config.solve), else to the ends of the lists in turn. The solver sets it
// only for the construction portfolio (construction_extension.hpp); a solve
// without one runs this to the end.

namespace detail {
// Whether a sequence solution's traits name an unassigned pool
// (SolutionTraits<S>::unassigned_list(s)).
template <typename Traits, typename Solution, typename = void>
struct TraitsNamePool : std::false_type {};
template <typename Traits, typename Solution>
struct TraitsNamePool<
        Traits, Solution,
        std::void_t<decltype(Traits::unassigned_list(std::declval<const Solution&>()))>>
    : std::true_type {};
}  // namespace detail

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
    int pool = config.solve != nullptr ? config.solve->unassigned_list : -1;
    if constexpr (detail::TraitsNamePool<Traits, Solution>::value) {
        pool = Traits::unassigned_list(solution);
    }
    for (std::size_t k = next; k < order.size(); ++k) {
        const int list =
                pool >= 0 && pool < list_count
                        ? pool
                        : static_cast<int>((k - next) % static_cast<std::size_t>(list_count));
        editor.insert(list, Traits::list_size(solution, list), order[k]);
    }
}

}  // namespace optimaru

#endif  // OPTIMARU_CONSTRUCT_CHEAPEST_INSERTION_HPP
