// The two small solutions of move_library_test.cpp and the libraries beside it: one of each
// shape, in a header of their own as a use case's are, since the test and a library compile it
// apart.
#ifndef OPTIMARU_TESTS_ENGINE_MOVE_LIBRARY_MODEL_HPP
#define OPTIMARU_TESTS_ENGINE_MOVE_LIBRARY_MODEL_HPP

#include <cstddef>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"

namespace toy {

// Every entity takes a value; the cost is |value - target|.
struct Levels {
    int values = 0;
    std::vector<int> target;
    std::vector<int> value;
    std::vector<char> pinned;
};

// Elements in ordered lists; the cost is the distance of neighbours in a list.
struct Lines {
    std::vector<int> place;  // of an element, on a line
    std::vector<std::vector<int>> lists;
};

}  // namespace toy

template <>
struct optimaru::SolutionTraits<toy::Levels> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const toy::Levels& s) { return static_cast<int>(s.value.size()); }
    static int value_count(const toy::Levels& s) { return s.values; }
    static int value_of(const toy::Levels& s, int e) {
        return s.value[static_cast<std::size_t>(e)];
    }
    static void assign(toy::Levels& s, int e, int v) { s.value[static_cast<std::size_t>(e)] = v; }
    static bool is_pinned(const toy::Levels& s, int e) {
        return !s.pinned.empty() && s.pinned[static_cast<std::size_t>(e)] != 0;
    }
};

template <>
struct optimaru::SolutionTraits<toy::Lines> {
    using Lines = toy::Lines;
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;
    static int list_count(const Lines& s) { return static_cast<int>(s.lists.size()); }
    static int element_count(const Lines& s) { return static_cast<int>(s.place.size()); }
    static int list_size(const Lines& s, int l) { return static_cast<int>(list(s, l).size()); }
    static int element_at(const Lines& s, int l, int p) {
        return list(s, l)[static_cast<std::size_t>(p)];
    }
    static void insert_element(Lines& s, int l, int p, int x) {
        list(s, l).insert(list(s, l).begin() + p, x);
    }
    static int remove_element(Lines& s, int l, int p) {
        const int x = element_at(s, l, p);
        list(s, l).erase(list(s, l).begin() + p);
        return x;
    }
    static void reverse_segment(Lines& s, int l, int first, int last) {
        for (; first < last; ++first, --last) {
            std::swap(list(s, l)[static_cast<std::size_t>(first)],
                      list(s, l)[static_cast<std::size_t>(last)]);
        }
    }

private:
    static const std::vector<int>& list(const Lines& s, int l) {
        return s.lists[static_cast<std::size_t>(l)];
    }
    static std::vector<int>& list(Lines& s, int l) { return s.lists[static_cast<std::size_t>(l)]; }
};

#endif  // OPTIMARU_TESTS_ENGINE_MOVE_LIBRARY_MODEL_HPP
