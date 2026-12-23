// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_UTILS_UNIQUE_IDS_HPP
#define OPTIMARU_UTILS_UNIQUE_IDS_HPP

#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>

namespace optimaru {

// An input check for a use case whose results are read by id (a map by vehicle id, a list of
// visit ids): two items with one id would fold into one entry there, and what the second one
// holds would be in no result. `items` is any range of objects with a std::string `id`;
// `what` names one of them in the message ("vehicle", "visit").
template <typename Items>
void require_unique_ids(const Items& items, const char* what) {
    std::unordered_set<std::string_view> seen;
    seen.reserve(items.size());
    for (const auto& item : items) {
        if (!seen.insert(item.id).second) {
            throw std::invalid_argument(std::string(what) + " id '" + item.id +
                                        "' is used more than once: every " + what +
                                        " needs an id of its own");
        }
    }
}

}  // namespace optimaru

#endif  // OPTIMARU_UTILS_UNIQUE_IDS_HPP
