#ifndef BP_MOVE_CUSTOM_REPACK_MOVE_HPP
#define BP_MOVE_CUSTOM_REPACK_MOVE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "bp/model/domain.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace bp {

// A small ruin and recreate on whole bins that respects colours and conflicts. EmptyBinMove checks
// the capacity only, so with colours or conflicts nearly all its moves break one and are rejected.
// This move empties a few light bins together, so that the items have somewhere new to go:
//
// 1. The source is one of the `candidates` lightest non-empty bins.
// 2. p partners (p uniform in 1..maxPartners) come from the 2p + 2 lightest other bins.
// 3. All their items come out and go back, heaviest first, each into the fullest open bin it fits:
//    room, no item of its colour, no conflict partner. Open are all non-empty bins but the source,
//    the emptied partners included.
// 4. An item that fits none goes back to the source, else into a new bin, which is open from then
//    on. With no empty bin left it goes to the source regardless.
//
// It saves a bin when every item found an open one. Otherwise it reshuffles the light bins at the
// same score, which gives the next move another packing. O(n) plus a scan of the open bins per
// moved item. Reads the lookups of ScoreCalculator::prepare().
class RepackMove final : public optimaru::MoveOperator<BinPackingProblem> {
public:
    static constexpr const char* kSetting = "repack";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "empty a light bin together with 1 to repack_partner_bins other light bins and put "
            "their "
            "items back best fit decreasing, without a new capacity, colour or conflict violation. "
            "It "
            "closes bins on instances with colours or conflicts.";

    template <typename Config>
    static std::unique_ptr<RepackMove> from(const Config& config) {
        return std::make_unique<RepackMove>(config.empty_bin_candidates,
                                            config.repack_partner_bins);
    }
    RepackMove(int candidates, int maxPartners)
        : candidates_(std::max(1, candidates)), maxPartners_(std::max(0, maxPartners)) {}

    const char* name() const override { return "repack"; }

    bool apply(optimaru::OperatorContext<BinPackingProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        BinPackingProblem& problem = ctx.editor.solution();
        const int n = problem.itemCount();
        const std::int64_t capacity = problem.binCapacity;

        // Load and items per bin, and the plan (every item's bin after the move), which starts as
        // the current assignment.
        load_.assign(static_cast<std::size_t>(n), 0);
        if (members_.size() < static_cast<std::size_t>(n))
            members_.resize(static_cast<std::size_t>(n));
        for (int b = 0; b < n; ++b) members_[b].clear();
        plan_.resize(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const int bin = problem.items[i].bin;
            plan_[i] = bin;
            if (bin >= 0) {
                load_[bin] += problem.items[i].weight;
                members_[bin].push_back(i);
            }
        }
        open_.assign(static_cast<std::size_t>(n), 0);
        used_.clear();
        for (int b = 0; b < n; ++b) {
            if (!members_[b].empty()) {
                used_.push_back({load_[b], rng(), b});
                open_[b] = 1;
            }
        }
        if (used_.size() < 2) return false;  // nowhere to move the items to

        // The lightest bins, enough for the source and the partner pool.
        const std::size_t k =
                std::min<std::size_t>(static_cast<std::size_t>(candidates_), used_.size());
        const std::size_t sorted = std::min<std::size_t>(
                used_.size(), k + 2 * static_cast<std::size_t>(maxPartners_) + 2);
        std::partial_sort(used_.begin(), used_.begin() + static_cast<std::ptrdiff_t>(sorted),
                          used_.end());
        // Source to the front; used_[1 .. sorted) stay the lightest others,
        // in order.
        const std::size_t pick = rng() % k;
        std::rotate(used_.begin(), used_.begin() + static_cast<std::ptrdiff_t>(pick),
                    used_.begin() + static_cast<std::ptrdiff_t>(pick) + 1);
        const int source = used_[0].bin;
        open_[source] = 0;

        // Partners: p of the 2p + 2 lightest others, into used_[1 .. 1 + p).
        std::size_t partners = 0;
        if (maxPartners_ > 0) {
            partners =
                    1 + static_cast<std::size_t>(rng() % static_cast<std::uint64_t>(maxPartners_));
            partners = std::min(partners, used_.size() - 1);
        }
        const std::size_t pool = std::min(used_.size() - 1, 2 * partners + 2);
        for (std::size_t p = 0; p < partners; ++p) {
            const std::size_t j = 1 + p + rng() % (pool - p);
            std::swap(used_[1 + p], used_[j]);
        }

        // Take every item out of the source and the partners.
        removed_.clear();
        for (std::size_t p = 0; p <= partners; ++p) {
            const int bin = used_[p].bin;
            for (int item : members_[bin]) {
                removed_.push_back(item);
                plan_[item] = -1;
            }
            members_[bin].clear();
            load_[bin] = 0;
        }
        optimaru::random_shuffle(removed_.begin(), removed_.end(), rng);
        std::stable_sort(removed_.begin(), removed_.end(), [&problem](int a, int b) {
            return problem.items[a].weight > problem.items[b].weight;
        });

        // Put them back, best fit decreasing over the open bins.
        int freshCursor = 0;
        for (int item : removed_) {
            const std::int64_t weight = problem.items[item].weight;
            int target = -1;
            std::int64_t bestRoom = 0;
            for (std::size_t c = 1; c < used_.size(); ++c) {
                const int bin = used_[c].bin;
                if (load_[bin] + weight > capacity) continue;
                const std::int64_t room = capacity - load_[bin] - weight;
                if (target >= 0 && (room > bestRoom || (room == bestRoom && bin > target)))
                    continue;
                if (!fits(problem, item, bin)) continue;
                target = bin;
                bestRoom = room;
            }
            if (target < 0) {
                if (load_[source] + weight <= capacity && fits(problem, item, source)) {
                    target = source;
                } else {
                    while (freshCursor < n && (open_[freshCursor] || freshCursor == source ||
                                               !members_[freshCursor].empty())) {
                        ++freshCursor;
                    }
                    if (freshCursor < n) {
                        target = freshCursor;
                        open_[target] = 1;
                        used_.push_back({0, 0, target});  // open from now on
                    } else {
                        target = source;  // every bin is in use: the acceptor judges
                    }
                }
            }
            plan_[item] = target;
            load_[target] += weight;
            members_[target].push_back(item);
        }

        moved_.clear();
        for (int item : removed_) {
            if (plan_[item] != problem.items[item].bin)
                moved_.push_back({item, problem.items[item].bin});
        }
        if (moved_.empty()) return false;  // every item went back where it was
        ctx.editor.begin_batch();
        for (const std::pair<int, int>& move : moved_) {
            ctx.editor.assign(move.first, plan_[move.first]);
            entities.push_back(move.first);
        }
        ctx.editor.end_batch();
        return true;
    }

    void undo_last(optimaru::OperatorContext<BinPackingProblem>& ctx) override {
        ctx.editor.begin_batch();
        for (const std::pair<int, int>& move : moved_) ctx.editor.assign(move.first, move.second);
        ctx.editor.end_batch();
    }

private:
    struct Candidate {
        std::int64_t load;
        std::uint64_t tieBreak;
        int bin;
        bool operator<(const Candidate& other) const {
            if (load != other.load) return load < other.load;
            return tieBreak < other.tieBreak;
        }
    };

    // No colour or conflict clash with what the plan has in `bin`. The caller checks the capacity.
    bool fits(const BinPackingProblem& problem, int item, int bin) const {
        const int cls = problem.colorClass[item];
        if (cls >= 0) {
            for (int other : members_[bin]) {
                if (problem.colorClass[other] == cls) return false;
            }
        }
        for (int partner : problem.conflictPartners[item]) {
            if (plan_[partner] == bin) return false;
        }
        return true;
    }

    int candidates_;
    int maxPartners_;

    // Scratch, reused across moves.
    std::vector<std::int64_t> load_;
    std::vector<std::vector<int>> members_;  // per bin, as planned
    std::vector<int> plan_;                  // per item: its bin after the move
    std::vector<char> open_;                 // per bin: may receive an item
    std::vector<Candidate> used_;            // [0] the source, then open bins
    std::vector<int> removed_;
    std::vector<std::pair<int, int>> moved_;  // (item, bin before the move)
};

}  // namespace bp

#endif  // BP_MOVE_CUSTOM_REPACK_MOVE_HPP
