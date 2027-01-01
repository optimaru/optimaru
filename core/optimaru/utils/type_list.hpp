// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_UTILS_TYPE_LIST_HPP
#define OPTIMARU_UTILS_TYPE_LIST_HPP

#include <cstddef>
#include <type_traits>

namespace optimaru {

// Names a type in a value, for TypeList::for_each.
template <typename T>
struct TypeTag {
    using type = T;
};

// A list of types, such as all constraints or moves of a use case (scripts/catalog.py writes them).
template <typename... Types>
struct TypeList {
    static constexpr std::size_t kSize = sizeof...(Types);

    // Calls visit(TypeTag<T>{}) for every type, in order.
    template <typename Visit>
    static void for_each(Visit&& visit) {
        (visit(TypeTag<Types>{}), ...);
    }

    // The position of T; kSize when it is not in the list.
    template <typename T>
    static constexpr std::size_t index_of() {
        std::size_t index = 0;
        (void)((std::is_same_v<T, Types> ? false : (++index, true)) && ...);
        return index;
    }
};

}  // namespace optimaru

#endif  // OPTIMARU_UTILS_TYPE_LIST_HPP
