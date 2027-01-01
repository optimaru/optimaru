#ifndef BP_MOVE_CUSTOM_SEPARATE_MOVE_HPP
#define BP_MOVE_CUSTOM_SEPARATE_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

#include "bp/model/domain.hpp"
#include "optimaru/move/custom/batch_move.hpp"
#include "optimaru/utils/random.hpp"

namespace bp {

// Takes an item away from one it must not share a bin with: another of its colour or a conflict
// partner. Once a few such clashes are left, a random change hardly ever touches one.
//
// The first clashing item from a random position on goes to the fullest other bin that has room and
// holds nothing it clashes with; an empty bin comes last. Without a clash there is no move, and a
// small move takes the step.
//
// A BatchMove: propose() says which item gets which bin, and the engine scores, writes and undoes
// it. O(n) per move, plus one pass over the bin of each item looked at. Reads the lookups of
// ScoreCalculator::prepare().
class SeparateMove final : public optimaru::BatchMove<BinPackingProblem> {
public:
    static constexpr const char* kSetting = "separate";
    static constexpr bool kDefaultOn = false;
    static constexpr const char* kDescription =
            "take one item out of a bin that holds another of its colour or a conflict partner, "
            "and put it into the fullest bin that takes it without a clash, or an empty one.";

    const char* name() const override { return "separate"; }

    bool propose(const BinPackingProblem& problem, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        const int n = problem.itemCount();
        load_.assign(static_cast<std::size_t>(n), 0);
        if (members_.size() < static_cast<std::size_t>(n))
            members_.resize(static_cast<std::size_t>(n));
        for (int b = 0; b < n; ++b) members_[b].clear();
        for (int i = 0; i < n; ++i) {
            const int bin = problem.items[i].bin;
            if (bin < 0) continue;
            load_[bin] += problem.items[i].weight;
            members_[bin].push_back(i);
        }

        const int first = optimaru::random_index(rng, n);
        int item = -1;
        for (int k = 0; k < n && item < 0; ++k) {
            const int candidate = (first + k) % n;
            const int bin = problem.items[candidate].bin;
            if (bin >= 0 && clashes(problem, candidate, members_[bin])) item = candidate;
        }
        if (item < 0) return false;

        // The fullest bin that takes the item cleanly. An empty bin is the least full one.
        int target = -1;
        for (int b = 0; b < n; ++b) {
            if (b == problem.items[item].bin) continue;
            if (load_[b] + problem.items[item].weight > problem.binCapacity) continue;
            if (target >= 0 && load_[b] <= load_[target]) continue;
            if (!clashes(problem, item, members_[b])) target = b;
        }
        if (target < 0) return false;
        changes.push_back({item, target});
        return true;
    }

private:
    // Whether one of `others` has the item's colour or is a conflict partner. Skips the item
    // itself.
    static bool clashes(const BinPackingProblem& problem, int item,
                        const std::vector<int>& others) {
        const int color = problem.colorClass[item];
        const std::vector<int>& partners = problem.conflictPartners[item];
        return std::any_of(others.begin(), others.end(), [&](int other) {
            if (other == item) return false;
            return (color >= 0 && problem.colorClass[other] == color) ||
                   std::find(partners.begin(), partners.end(), other) != partners.end();
        });
    }

    // Reused across moves.
    std::vector<std::int64_t> load_;
    std::vector<std::vector<int>> members_;
};

}  // namespace bp

#endif  // BP_MOVE_CUSTOM_SEPARATE_MOVE_HPP
