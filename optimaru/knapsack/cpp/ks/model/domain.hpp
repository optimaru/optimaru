#ifndef KS_DOMAIN_HPP
#define KS_DOMAIN_HPP

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace ks {

// The engine's own score, without a medium level. Every raw cost is an integer; soft is a double,
// exact for these magnitudes (< 2^53).
using Score = optimaru::Score;

// The values of Item::selected. An item is undecided only during a ruin, or when a C++ caller
// leaves it so; it counts as not selected.
constexpr int kUndecided = -1;
constexpr int kNotSelected = 0;
constexpr int kSelected = 1;

// An extra capacity. A list in the order of the declaration, which is the order of the constraint's
// terms: a dict from Python would arrive as a sorted std::map.
struct Resource {
    std::string id;
    std::int64_t capacity = 0;
};

// An item. `selected` is the decision variable: 1 = selected, 0 = not, -1 = undecided.
struct Item {
    std::string id;
    std::int64_t weight = 1;
    std::int64_t value = 0;
    // Usage per resource id; ids without a declared Resource are ignored.
    std::map<std::string, std::int64_t> resourceUsage;
    // Indices of the items that must be selected with this one. A repeat counts again; a
    // self-dependency is never violated.
    std::vector<int> requiredItems;

    int selected = kNotSelected;  // decision variable

    bool isSelected() const { return selected == kSelected; }
};

// Between minSelected and maxSelected of `items` (distinct indices) must be selected. No
// maxSelected = the group size.
struct SelectionGroup {
    std::string id;
    std::vector<int> items;
    int minSelected = 0;
    std::optional<int> maxSelected;

    int effectiveMax() const { return maxSelected ? *maxSelected : static_cast<int>(items.size()); }
};

// An item and one it requires.
struct Dependency {
    int item;
    int required;
};

struct KnapsackProblem {
    std::int64_t capacity = 0;  // maximum total selected weight
    std::vector<Item> items;
    std::vector<Resource> resources;
    // Item indices. A repeated one counts once per entry.
    std::vector<int> mandatoryItems;
    std::vector<int> forbiddenItems;
    std::vector<SelectionGroup> selectionGroups;

    // True: the search starts from the current selection, and the construction decides the
    // undecided items. Every solve resets it to false.
    bool warmStart = false;

    // No weights here: the defaults are the components' kDefaultWeight, and a caller changes them
    // in the constraint assembly.

    Score score;

    // Derived lookups, rebuilt by ScoreCalculator::prepare(), which every entry point calls.
    bool prepared = false;
    // Per item: (index of a declared resource, amount).
    std::vector<std::vector<std::pair<int, std::int64_t>>> itemResources;
    // Per item: how often mandatoryItems / forbiddenItems list it.
    std::vector<int> mandatoryCount;
    std::vector<int> forbiddenCount;
    // Per item: the selection groups that list it.
    std::vector<std::vector<int>> itemGroups;
    // Every dependency, self-dependencies too (they cost 0).
    std::vector<Dependency> dependencies;
    // Per item: the dependencies in which it is the item / the required one. Self-dependencies are
    // in neither, so a flip never counts one twice.
    std::vector<std::vector<int>> dependenciesAsItem;
    std::vector<std::vector<int>> dependenciesAsRequired;

    int itemCount() const { return static_cast<int>(items.size()); }

    std::int64_t totalWeight() const {
        std::int64_t total = 0;
        for (const Item& item : items) {
            if (item.isSelected()) total += item.weight;
        }
        return total;
    }

    std::int64_t totalValue() const {
        std::int64_t total = 0;
        for (const Item& item : items) {
            if (item.isSelected()) total += item.value;
        }
        return total;
    }

    // The current value per item (-1, 0 or 1).
    std::vector<int> assignment() const {
        std::vector<int> out;
        out.reserve(items.size());
        for (const Item& item : items) out.push_back(item.selected);
        return out;
    }
};

}  // namespace ks

// Entities are items, the variable is Item::selected, the values are 0 and 1. So a change move is a
// flip, and a swap trades a selected item for an unselected one.
template <>
struct optimaru::SolutionTraits<ks::KnapsackProblem> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const ks::KnapsackProblem& problem) { return problem.itemCount(); }
    static int value_count(const ks::KnapsackProblem& /*problem*/) { return 2; }
    static int value_of(const ks::KnapsackProblem& problem, int itemIndex) {
        return problem.items[itemIndex].selected;
    }
    static void assign(ks::KnapsackProblem& problem, int itemIndex, int value) {
        problem.items[itemIndex].selected = value;
    }
};

#endif  // KS_DOMAIN_HPP
