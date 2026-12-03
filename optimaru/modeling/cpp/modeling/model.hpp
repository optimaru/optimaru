// The two solutions a Python model solves: one of the engine's two shapes each.
//
//   AssignmentSolution  every entity takes one value of [0, value_count); with
//                       unassigned entities allowed, the last value is "none"
//                       (value_count = the model's values + 1).
//   ListSolution        every element sits in one of the lists, in order; with
//                       unassigned elements allowed, the last list is the pool
//                       of the unassigned ones (Settings::unassigned_list).
//
// The engine reads both through SolutionTraits, exactly as it reads a built-in
// use case's solution, so the whole search (construction, the move mix, the
// strategies, ruin & recreate, the acceptors, the limits) runs on them unchanged.
#ifndef MODELING_MODEL_HPP
#define MODELING_MODEL_HPP

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#include "optimaru/score/levels.hpp"
#include "optimaru/solution/solution_traits.hpp"

namespace modeling {

// Medium folds into the engine's soft level as medium * 10^9 + soft, as in
// vehicle routing: a medium unit outweighs any soft total below 10^9.
inline constexpr double kMediumUnit = 1e9;

struct AssignmentSolution {
    int value_count = 0;       // the model's values, plus "none" when allowed
    int none = -1;             // the "none" value, or -1 when every entity needs a value
    std::vector<int> values;   // per entity; -1 = not placed yet (construction places it)
    std::vector<char> pinned;  // per entity; a pinned entity keeps its value
};

struct ListSolution {
    int element_count = 0;
    int pool = -1;  // the list of the unassigned elements, or -1 when every one needs a list
    std::vector<std::vector<int>> lists;  // the model's lists, then the pool
};

}  // namespace modeling

template <>
struct optimaru::SolutionTraits<modeling::AssignmentSolution> {
    using S = modeling::AssignmentSolution;
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const S& s) { return static_cast<int>(s.values.size()); }
    static int value_count(const S& s) { return s.value_count; }
    static int value_of(const S& s, int entity) {
        return s.values[static_cast<std::size_t>(entity)];
    }
    static void assign(S& s, int entity, int value) {
        s.values[static_cast<std::size_t>(entity)] = value;
    }
    static bool is_pinned(const S& s, int entity) {
        return s.pinned[static_cast<std::size_t>(entity)] != 0;
    }
};

template <>
struct optimaru::SolutionTraits<modeling::ListSolution> {
    using S = modeling::ListSolution;
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;
    static int list_count(const S& s) { return static_cast<int>(s.lists.size()); }
    static int element_count(const S& s) { return s.element_count; }
    static int list_size(const S& s, int list) {
        return static_cast<int>(s.lists[static_cast<std::size_t>(list)].size());
    }
    static int element_at(const S& s, int list, int position) {
        return s.lists[static_cast<std::size_t>(list)][static_cast<std::size_t>(position)];
    }
    static void insert_element(S& s, int list, int position, int element) {
        auto& l = s.lists[static_cast<std::size_t>(list)];
        l.insert(l.begin() + position, element);
    }
    static int remove_element(S& s, int list, int position) {
        auto& l = s.lists[static_cast<std::size_t>(list)];
        const int element = l[static_cast<std::size_t>(position)];
        l.erase(l.begin() + position);
        return element;
    }
    static void reverse_segment(S& s, int list, int first, int last) {
        auto& l = s.lists[static_cast<std::size_t>(list)];
        std::reverse(l.begin() + first, l.begin() + last + 1);
    }
};

template <>
struct optimaru::MediumFoldOf<modeling::AssignmentSolution> {
    static constexpr optimaru::MediumFold value =
            optimaru::MediumFold::into_soft(modeling::kMediumUnit);
};

template <>
struct optimaru::MediumFoldOf<modeling::ListSolution> {
    static constexpr optimaru::MediumFold value =
            optimaru::MediumFold::into_soft(modeling::kMediumUnit);
};

#endif  // MODELING_MODEL_HPP
