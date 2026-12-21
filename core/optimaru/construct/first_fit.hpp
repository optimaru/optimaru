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

// ---------------------------------------------------------------------------
// First fit (assignment shape)
// ---------------------------------------------------------------------------
// Give every entity without a value, in initialization order, the value with
// the best score at that point. With a difficulty hook this is first fit
// decreasing. When config.stop_requested is set and answers true (asked
// before each entity), the rest take the first value without a scan. The
// solver sets it only for the construction portfolio (construction_extension.hpp);
// a solve without one runs this to the end.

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
    // Value 0 is always in the domain (0..value_count - 1, value_count > 0 above). A pinned
    // entity without a value is in `uninitialized` as before (the scan gave it one too).
    for (std::size_t k = next; k < order.size(); ++k) editor.assign(order[k], 0);
}

}  // namespace optimaru

#endif  // OPTIMARU_CONSTRUCT_FIRST_FIT_HPP
