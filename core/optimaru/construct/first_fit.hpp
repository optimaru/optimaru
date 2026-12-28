// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_CONSTRUCT_FIRST_FIT_HPP
#define OPTIMARU_CONSTRUCT_FIRST_FIT_HPP

#include <vector>

#include "optimaru/construct/initialization_order.hpp"
#include "optimaru/construct/placement.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/settings.hpp"

namespace optimaru {

// First fit (assignment shape): gives every entity without a value, in initialization order, the
// value with the best score at that point; first fit decreasing with a difficulty hook. Once
// config.stop_requested answers true, the rest take the first value without a scan.

template <typename Solution>
void first_fit(Editor<Solution>& editor, const ConstructionSettings& config) {
    using Traits = SolutionTraits<Solution>;
    static_assert(Traits::shape == Shape::Assignment, "first_fit builds an assignment");
    Solution& solution = editor.solution();
    const int entity_count = Traits::entity_count(solution);
    const int value_count = Traits::value_count(solution);
    if (value_count == 0) return;
    std::vector<int> uninitialized;
    for (int e = 0; e < entity_count; ++e) {
        if (Traits::value_of(solution, e) < 0) uninitialized.push_back(e);
    }
    const std::vector<int> order = optimaru::initialization_order(uninitialized, config.difficulty);
    std::size_t next = 0;
    for (; next < order.size(); ++next) {
        if (config.stop_requested && config.stop_requested()) break;
        optimaru::place_best_value(editor, order[next], value_count);
    }
    // Value 0 is always in the domain (value_count > 0 above).
    for (std::size_t k = next; k < order.size(); ++k) editor.assign(order[k], 0);
}

}  // namespace optimaru

#endif  // OPTIMARU_CONSTRUCT_FIRST_FIT_HPP
