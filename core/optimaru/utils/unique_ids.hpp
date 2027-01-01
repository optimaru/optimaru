// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_UTILS_UNIQUE_IDS_HPP
#define OPTIMARU_UTILS_UNIQUE_IDS_HPP

#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>

namespace optimaru {

namespace detail {

// The one wording of the checks below: the Python tests and the guides quote it.
[[noreturn]] inline void throw_key_used_twice(const char* what, const char* key_name,
                                              const std::string& key) {
    throw std::invalid_argument(std::string(what) + " " + key_name + " '" + key +
                                "' is used more than once: every " + what + " needs its own " +
                                key_name);
}

}  // namespace detail

// An input check for a use case whose results are read by id, where two items with one id would
// fold into one entry. `items` is any range, `key` the member the results name them by, `what` one
// item in the message ("talk") and `key_name` the member ("code").
template <typename Items, typename Item>
void require_unique_keys(const Items& items, std::string Item::* key, const char* what,
                         const char* key_name) {
    std::unordered_set<std::string_view> seen;
    seen.reserve(items.size());
    for (const auto& item : items) {
        if (!seen.insert(item.*key).second) detail::throw_key_used_twice(what, key_name, item.*key);
    }
}

// The same for a whole-number key.
template <typename Items, typename Item, typename Key,
          typename = std::enable_if_t<std::is_integral_v<Key>>>
void require_unique_keys(const Items& items, Key Item::* key, const char* what,
                         const char* key_name) {
    std::unordered_set<Key> seen;
    seen.reserve(items.size());
    for (const auto& item : items) {
        if (!seen.insert(item.*key).second) {
            detail::throw_key_used_twice(what, key_name, std::to_string(item.*key));
        }
    }
}

// The usual case: the member is `id` ("vehicle", "visit"), text or number.
template <typename Items>
void require_unique_ids(const Items& items, const char* what) {
    require_unique_keys(items, &Items::value_type::id, what, "id");
}

}  // namespace optimaru

#endif  // OPTIMARU_UTILS_UNIQUE_IDS_HPP
