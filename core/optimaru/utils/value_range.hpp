// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_UTILS_VALUE_RANGE_HPP
#define OPTIMARU_UTILS_VALUE_RANGE_HPP

#include <stdexcept>
#include <string>

namespace optimaru {

// An input check for the values a problem comes with: -1 (unassigned) or a position below
// `count`. The scoring indexes its tables with them, so a value past the end would read other
// memory. `what` names the entity in the message ("stay") and `valueName` its member ("bed").
inline void require_value_in_range(int value, int count, const char* what, const std::string& id,
                                   const char* valueName) {
    if (value >= -1 && value < count) return;
    throw std::invalid_argument(std::string(what) + " " + id + ": " + valueName + " " +
                                std::to_string(value) + " is out of range -1.." +
                                std::to_string(count - 1));
}

// The same for every item of a list: `value` is the member that holds it, and the items have an
// `id`.
template <typename Items, typename Item>
void require_values_in_range(const Items& items, int Item::* value, int count, const char* what,
                             const char* valueName) {
    for (const auto& item : items) {
        require_value_in_range(item.*value, count, what, item.id, valueName);
    }
}

}  // namespace optimaru

#endif  // OPTIMARU_UTILS_VALUE_RANGE_HPP
