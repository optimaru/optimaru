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

// ---------------------------------------------------------------------------
// SeparateMove — take an item away from the one it must not share a bin with
// ---------------------------------------------------------------------------
// The change move draws any item and any bin, so once a few clashes are left
// (two items of one colour, or a conflict pair) most of its draws touch none
// of them. This move starts from a clash: the first clashing item from a random
// position on goes to the fullest other bin that has room for it and holds
// nothing it clashes with, or to an empty bin when there is none. No clash
// anywhere = no move, and a small move takes the step.
//
// It is a BatchMove: propose() says which item gets which bin, and the engine
// scores, writes and undoes it.
//
// Cost per move: an O(n) census, and one pass over the items of a bin for each
// item looked at. Reads the derived facts of ScoreCalculator::prepare.
class SeparateMove final : public optimaru::BatchMove<BinPackingProblem> {
public:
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

        // The fullest bin that takes the item cleanly; an empty bin is the
        // least full one, so it is taken only when no other is left.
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
    // Whether `item` shares its colour or a conflict pair with one of `others`
    // (itself skipped).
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

    // Scratch, reused across moves.
    std::vector<std::int64_t> load_;
    std::vector<std::vector<int>> members_;
};

}  // namespace bp

#endif  // BP_MOVE_CUSTOM_SEPARATE_MOVE_HPP
