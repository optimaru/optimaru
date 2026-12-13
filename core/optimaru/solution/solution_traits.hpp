// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SOLUTION_SOLUTION_TRAITS_HPP
#define OPTIMARU_SOLUTION_SOLUTION_TRAITS_HPP

#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

namespace optimaru {

// Which shape a solution's decisions take.
//   Assignment  every entity takes one value from [0, value_count)
//   Sequence    elements are placed, in order, into one of several lists
enum class Shape { Assignment, Sequence };

// ---------------------------------------------------------------------------
// SolutionTraits
// ---------------------------------------------------------------------------
// How the engine reads and writes a solution without knowing its types. A use
// case specializes this template for its solution class, says which Shape it
// has, and provides the matching static hooks.
//
// Assignment: one int value per entity, in [0, value_count); -1 = unassigned.
//
//   template <>
//   struct optimaru::SolutionTraits<MySolution> {
//       static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
//       static int entity_count(const MySolution&);
//       static int value_count(const MySolution&);
//       static int value_of(const MySolution&, int entity_index);
//       static void assign(MySolution&, int entity_index, int value);
//       // optional, see below:
//       static bool is_pinned(const MySolution&, int entity_index);
//   };
//
// Sequence: list_count lists of element ids (e.g. vehicles holding visit
// sequences); every element id in [0, element_count) is in at most one list,
// and one in no list is unassigned.
//
//   template <>
//   struct optimaru::SolutionTraits<MySolution> {
//       static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;
//       static int list_count(const MySolution&);
//       static int element_count(const MySolution&);
//       static int list_size(const MySolution&, int list_index);
//       static int element_at(const MySolution&, int list_index, int position);
//       static void insert_element(MySolution&, int list_index, int position, int element);
//       static int remove_element(MySolution&, int list_index, int position);  // -> element
//       static void reverse_segment(MySolution&, int list_index, int first, int last);
//   };
template <typename Solution>
struct SolutionTraits;  // no primary definition: each solution specializes it

// ---------------------------------------------------------------------------
// Pinning (assignment shape, optional)
// ---------------------------------------------------------------------------
// Traits MAY declare `static bool is_pinned(const Solution&, int entity)`. A
// pinned entity keeps its current value and counts toward every constraint,
// but is never moved, picked as a swap partner or ruined. It must have a
// value: solving throws std::invalid_argument for a pinned entity that is
// unassigned. With every entity pinned there is no local search at all.
// Traits without the hook pin nothing.
namespace detail {
template <class T, class S, class = void>
struct has_is_pinned : std::false_type {};
template <class T, class S>
struct has_is_pinned<T, S, std::void_t<decltype(T::is_pinned(std::declval<const S&>(), 0))>>
    : std::true_type {};
}  // namespace detail

// ---------------------------------------------------------------------------
// Unassigned pool (sequence shape, optional)
// ---------------------------------------------------------------------------
// Traits MAY declare `static int unassigned_list(const Solution&)`: the list
// that holds the elements the solution does not route (vehicle routing,
// pickup and delivery). unassigned_list_of returns it, or -1 without the hook.
namespace detail {
template <class T, class S, class = void>
struct has_unassigned_list : std::false_type {};
template <class T, class S>
struct has_unassigned_list<T, S,
                           std::void_t<decltype(T::unassigned_list(std::declval<const S&>()))>>
    : std::true_type {};
}  // namespace detail

template <class Traits, class Solution>
inline constexpr bool has_unassigned_list_v = detail::has_unassigned_list<Traits, Solution>::value;

template <class Traits, class Solution>
inline int unassigned_list_of(const Solution& solution) {
    if constexpr (detail::has_unassigned_list<Traits, Solution>::value) {
        return Traits::unassigned_list(solution);
    } else {
        return -1;
    }
}

template <class Traits, class Solution>
inline bool entity_is_pinned(const Solution& solution, int entity) {
    if constexpr (detail::has_is_pinned<Traits, Solution>::value) {
        return Traits::is_pinned(solution, entity);
    } else {
        return false;
    }
}

// A pinned entity keeps its value, so it needs one. Runs on the calling thread,
// before any solver thread starts: an exception escaping one ends the process.
template <class Traits, class Solution>
inline void require_pinned_values(const Solution& solution) {
    if constexpr (Traits::shape == Shape::Assignment &&
                  detail::has_is_pinned<Traits, Solution>::value) {
        const int n = Traits::entity_count(solution);
        for (int e = 0; e < n; ++e) {
            if (Traits::is_pinned(solution, e) && Traits::value_of(solution, e) < 0) {
                throw std::invalid_argument("entity " + std::to_string(e) +
                                            " is pinned but has no value");
            }
        }
    }
}

}  // namespace optimaru

#endif  // OPTIMARU_SOLUTION_SOLUTION_TRAITS_HPP
