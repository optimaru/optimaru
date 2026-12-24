// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SOLUTION_SOLUTION_TRAITS_HPP
#define OPTIMARU_SOLUTION_SOLUTION_TRAITS_HPP

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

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
    if constexpr (has_unassigned_list_v<Traits, Solution>) {
        return Traits::unassigned_list(solution);
    } else {
        return -1;
    }
}

// ---------------------------------------------------------------------------
// Unassigned value (assignment shape, optional)
// ---------------------------------------------------------------------------
// Traits MAY declare `static int unassigned_value(const Solution&)`: the value
// that stands for "left without one" (bed allocation's "no bed"), where a use
// case keeps that choice inside the value range. unassigned_value_of returns
// it, or -1, no entity's value, without the hook.
namespace detail {
template <class T, class S, class = void>
struct has_unassigned_value : std::false_type {};
template <class T, class S>
struct has_unassigned_value<T, S,
                            std::void_t<decltype(T::unassigned_value(std::declval<const S&>()))>>
    : std::true_type {};
}  // namespace detail

template <class Traits, class Solution>
inline int unassigned_value_of(const Solution& solution) {
    if constexpr (detail::has_unassigned_value<Traits, Solution>::value) {
        return Traits::unassigned_value(solution);
    } else {
        return -1;
    }
}

// ---------------------------------------------------------------------------
// Alike lists (sequence shape, optional)
// ---------------------------------------------------------------------------
// Traits MAY declare `static bool lists_alike(const Solution&, int a, int b)`: true when lists a
// and b differ in nothing but their elements, so that any content scores the same in either (two
// vehicles of one fleet with the same capacity, depots, hours and costs). When the objective
// also scores alike lists alike (Objective::alike_lists_score_alike: no constraint reads a list's
// id), the granular local search and the repair try one empty list of each kind instead of every
// empty list. Traits without the hook have no two lists alike.
namespace detail {
template <class T, class S, class = void>
struct has_lists_alike : std::false_type {};
template <class T, class S>
struct has_lists_alike<T, S, std::void_t<decltype(T::lists_alike(std::declval<const S&>(), 0, 0))>>
    : std::true_type {};
}  // namespace detail

template <class Traits, class Solution>
inline bool lists_alike(const Solution& solution, int a, int b) {
    if constexpr (detail::has_lists_alike<Traits, Solution>::value) {
        return a == b || Traits::lists_alike(solution, a, b);
    } else {
        return a == b;
    }
}

// The kind of every list (the first list alike to it), computed once per solve, and one pass at a
// time over the empty lists that picks one list of each kind. Used by the moves that try the
// empty lists (the granular local search, the repair's candidate places).
template <class Traits, class Solution>
class EmptyListKinds {
public:
    // Calls visit(l) for the empty lists l other than `skip_a` and `skip_b`, in list order: one of
    // each kind when `grouped` (the objective scores alike lists alike), else every one. Stops at
    // the first visit that returns true.
    template <class Visit>
    void for_each_empty(const Solution& solution, int skip_a, int skip_b, bool grouped,
                        Visit&& visit) {
        const int list_count = Traits::list_count(solution);
        if (grouped) begin_pass(solution);
        for (int l = 0; l < list_count; ++l) {
            if (l == skip_a || l == skip_b || Traits::list_size(solution, l) != 0) continue;
            if (grouped && !first_of_kind(l)) continue;
            if (visit(l)) return;
        }
    }

    // A pass over the lists: first_of_kind(l) is true for the first list of each kind it is asked
    // about since begin_pass().
    void begin_pass(const Solution& solution) {
        // The kinds are the lists' fields, fixed for one solve: classified again only for another
        // solution or another number of lists.
        const int list_count = Traits::list_count(solution);
        if (&solution != classified_ || static_cast<int>(kind_.size()) != list_count) {
            classify(solution, list_count);
            classified_ = &solution;
        }
        ++stamp_;
    }
    // Requires begin_pass(solution) first, for the solution `l` belongs to.
    bool first_of_kind(int l) {
        std::uint64_t& tried = tried_[static_cast<std::size_t>(kind_[static_cast<std::size_t>(l)])];
        if (tried == stamp_) return false;
        tried = stamp_;
        return true;
    }

private:
    void classify(const Solution& solution, int list_count) {
        kind_.assign(static_cast<std::size_t>(list_count), -1);
        std::vector<int> representatives;
        for (int l = 0; l < list_count; ++l) {
            for (int r : representatives) {
                if (lists_alike<Traits>(solution, r, l)) {
                    kind_[static_cast<std::size_t>(l)] = r;
                    break;
                }
            }
            if (kind_[static_cast<std::size_t>(l)] < 0) {
                kind_[static_cast<std::size_t>(l)] = l;
                representatives.push_back(l);
            }
        }
        tried_.assign(static_cast<std::size_t>(list_count), 0);
        stamp_ = 0;
    }

    const Solution* classified_ = nullptr;
    std::vector<int> kind_;
    std::vector<std::uint64_t> tried_;
    std::uint64_t stamp_ = 0;
};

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
