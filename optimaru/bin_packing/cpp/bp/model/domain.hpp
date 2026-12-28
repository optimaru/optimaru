#ifndef BP_DOMAIN_HPP
#define BP_DOMAIN_HPP

#include <algorithm>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace bp {

// The engine's own score, without a medium level.
using Score = optimaru::Score;

// An item. `bin` is the decision variable: a 0-based index below the item count (n bins always
// suffice), -1 = unassigned. A solve assigns every item.
struct Item {
    std::string id;
    std::int64_t weight = 0;  // > 0 (one-dimensional size)
    int bin = -1;             // decision variable; -1 == unassigned
    // nullopt = no colour. Items of one colour should not share a bin (colorConflictCost).
    std::optional<std::string> color;

    bool isAssigned() const { return bin >= 0; }
};

struct BinPackingProblem {
    std::int64_t binCapacity = 0;  // the capacity of every (identical) bin
    std::vector<Item> items;
    // Pairs of item ids that must not share a bin. A repeated or reversed pair counts once per
    // listing.
    std::vector<std::pair<std::string, std::string>> conflicts;

    // No weights here: the defaults are the components' kDefaultWeight, and a caller changes them
    // in the constraint assembly.

    // True: the search starts from the items' bins, and the construction places the items at -1.
    // False: the input bins are ignored. Every solve resets it to false.
    bool warmStart = false;

    Score score;

    // Set by ScoreCalculator::prepare(), which builds the lookups below only while it is false.
    // Clear it after editing `items` or `conflicts` (the Python setters do).
    bool prepared = false;
    // Per item: the index of its colour, or -1 for no colour or one that no other item has.
    std::vector<int> colorClass;
    int colorClassCount = 0;
    // The conflicts as item indices, in listing order.
    std::vector<std::pair<int, int>> conflictPairs;
    // Per item: its conflict partners. A pair listed twice is in here twice.
    std::vector<std::vector<int>> conflictPartners;

    int itemCount() const { return static_cast<int>(items.size()); }

    int binCount() const { return itemCount(); }

    // The number of bins with at least one item.
    int binsUsed() const {
        std::vector<int> bins;
        bins.reserve(items.size());
        for (const Item& item : items) {
            if (item.bin >= 0) bins.push_back(item.bin);
        }
        std::sort(bins.begin(), bins.end());
        return static_cast<int>(std::unique(bins.begin(), bins.end()) - bins.begin());
    }

    // The load of every bin 0..max bin, empty ones as 0; [] when no item is assigned. Throws
    // std::invalid_argument for a bin outside -1..item count - 1.
    std::vector<std::int64_t> binLoads() const {
        int top = -1;
        for (const Item& item : items) {
            if (item.bin < -1 || item.bin >= binCount()) {
                throw std::invalid_argument("item '" + item.id + "' has bin " +
                                            std::to_string(item.bin) + ", outside -1.." +
                                            std::to_string(binCount() - 1));
            }
            top = std::max(top, item.bin);
        }
        std::vector<std::int64_t> loads(static_cast<std::size_t>(top + 1), 0);
        for (const Item& item : items) {
            if (item.bin >= 0) loads[item.bin] += item.weight;
        }
        return loads;
    }

    // The current bin per item (-1 = unassigned).
    std::vector<int> assignment() const {
        std::vector<int> out;
        out.reserve(items.size());
        for (const Item& item : items) out.push_back(item.bin);
        return out;
    }

    // Writes every bin. The range is checked by the next ScoreCalculator::prepare().
    void setAssignment(const std::vector<int>& bins) {
        if (bins.size() != items.size()) {
            throw std::invalid_argument("assignment length must equal the item count");
        }
        for (std::size_t i = 0; i < bins.size(); ++i) items[i].bin = bins[i];
    }
};

}  // namespace bp

// Entities are items, the variable is Item::bin, the values are the bins 0..n-1.
template <>
struct optimaru::SolutionTraits<bp::BinPackingProblem> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const bp::BinPackingProblem& problem) { return problem.itemCount(); }
    static int value_count(const bp::BinPackingProblem& problem) { return problem.binCount(); }
    static int value_of(const bp::BinPackingProblem& problem, int item) {
        return problem.items[item].bin;
    }
    static void assign(bp::BinPackingProblem& problem, int item, int bin) {
        problem.items[item].bin = bin;
    }
};

#endif  // BP_DOMAIN_HPP
