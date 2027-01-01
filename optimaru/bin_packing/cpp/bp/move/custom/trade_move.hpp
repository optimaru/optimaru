#ifndef BP_MOVE_CUSTOM_TRADE_MOVE_HPP
#define BP_MOVE_CUSTOM_TRADE_MOVE_HPP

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

// Trades items between two bins so that one of them gets fuller. A bin closes only once the other
// bins have taken up its whole load, and no change or swap leads there, because the score counts
// bins only.
//
// Takes one bin (every second time one of the `candidates` lightest, else any) and up to
// kMaxPartners others. With each partner it tries every trade of up to two items against up to two
// that keeps both bins within the capacity and the fuller one at least as full. It makes the trade
// that raises the sum of squared loads most, ties random. A trade that raises nothing is made too
// when there is no better: that is how items get out of a full bin.
//
// FillLateAcceptance has to run with it: plain late acceptance lets the change and swap moves undo
// the trades. Checks the capacity only; an overfull bin takes part in no trade. O(n) plus at most
// 37 x 37 trades per partner (kMaxItems items of a bin).
class TradeMove final : public optimaru::MoveOperator<BinPackingProblem> {
public:
    static constexpr std::size_t kMaxItems = 8;
    static constexpr std::size_t kMaxPartners = 16;

    static constexpr const char* kSetting = "trade";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "trade up to two items of one bin for up to two of another so that the fuller bin gets "
            "fuller, or, when no trade does that, so that both keep their loads with other items. "
            "It "
            "works towards closing a bin while the number of bins stands still.";

    template <typename Config>
    static std::unique_ptr<TradeMove> from(const Config& config) {
        return std::make_unique<TradeMove>(config.empty_bin_candidates);
    }
    explicit TradeMove(int candidates) : candidates_(std::max(1, candidates)) {}

    const char* name() const override { return "trade"; }

    bool apply(optimaru::OperatorContext<BinPackingProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        BinPackingProblem& problem = ctx.editor.solution();
        const int n = problem.itemCount();
        const std::int64_t capacity = problem.binCapacity;

        // Load and items per bin.
        load_.assign(static_cast<std::size_t>(n), 0);
        if (members_.size() < static_cast<std::size_t>(n))
            members_.resize(static_cast<std::size_t>(n));
        for (int b = 0; b < n; ++b) members_[b].clear();
        for (int i = 0; i < n; ++i) {
            const int bin = problem.items[i].bin;
            if (bin >= 0) {
                load_[bin] += problem.items[i].weight;
                members_[bin].push_back(i);
            }
        }
        used_.clear();
        for (int b = 0; b < n; ++b) {
            if (!members_[b].empty()) used_.push_back({load_[b], rng(), b});
        }
        if (used_.size() < 2) return false;  // no second bin to trade with

        // The first bin, to the front: one of the k lightest, or any.
        std::size_t pick = rng() % used_.size();
        if (rng() % 2 == 0) {
            const std::size_t k =
                    std::min<std::size_t>(static_cast<std::size_t>(candidates_), used_.size());
            std::partial_sort(used_.begin(), used_.begin() + static_cast<std::ptrdiff_t>(k),
                              used_.end());
            pick = rng() % k;
        }
        std::swap(used_[0], used_[pick]);
        const int first = used_[0].bin;
        parts(problem, members_[first], rng, give_);

        // The best trade over the partners, drawn without repetition.
        double best = -1.0;
        std::uint64_t ties = 0;
        Part give{}, take{};
        int partner = -1;
        const std::size_t partners = std::min(kMaxPartners, used_.size() - 1);
        for (std::size_t p = 0; p < partners; ++p) {
            std::swap(used_[1 + p], used_[1 + p + rng() % (used_.size() - 1 - p)]);
            const int other = used_[1 + p].bin;
            parts(problem, members_[other], rng, take_);
            const std::int64_t fuller = std::max(load_[first], load_[other]);
            const std::int64_t lighter = std::min(load_[first], load_[other]);
            for (const Part& given : give_) {
                for (const Part& taken : take_) {
                    // The same weights change hands, or the two bins swap their whole contents.
                    if (given.weight == taken.weight && sameWeights(problem, given, taken))
                        continue;
                    if (count(given) == members_[first].size() &&
                        count(taken) == members_[other].size())
                        continue;
                    const std::int64_t change = given.weight - taken.weight;
                    const std::int64_t top = std::max(load_[first] - change, load_[other] + change);
                    if (top > capacity || top < fuller) continue;
                    // Half the rise of the two squared loads.
                    const double gain =
                            static_cast<double>(top - fuller) * static_cast<double>(top - lighter);
                    if (gain < best) continue;
                    if (gain > best) {
                        best = gain;
                        ties = 0;
                    }
                    if (rng() % ++ties != 0) continue;  // uniform among the equal ones
                    give = given;
                    take = taken;
                    partner = other;
                }
            }
        }
        if (partner < 0) return false;

        moved_.clear();
        for (int item : {give.first, give.second}) {
            if (item >= 0) moved_.push_back({item, first});
        }
        for (int item : {take.first, take.second}) {
            if (item >= 0) moved_.push_back({item, partner});
        }
        ctx.editor.begin_batch();
        for (const std::pair<int, int>& move : moved_) {
            ctx.editor.assign(move.first, move.second == first ? partner : first);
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

    // What one bin puts into a trade: no item, one or two (-1 = none).
    struct Part {
        int first = -1;
        int second = -1;
        std::int64_t weight = 0;
    };

    // Every part of a bin: nothing, each item, each pair. A bin with more than kMaxItems items
    // gives a uniform sample of that many.
    static void parts(const BinPackingProblem& problem, std::vector<int>& items,
                      std::mt19937_64& rng, std::vector<Part>& out) {
        std::size_t count = items.size();
        if (count > kMaxItems) {
            count = kMaxItems;
            for (std::size_t i = 0; i < count; ++i)
                std::swap(items[i], items[i + rng() % (items.size() - i)]);
        }
        out.clear();
        out.push_back({});
        for (std::size_t a = 0; a < count; ++a) {
            const std::int64_t weight = problem.items[items[a]].weight;
            out.push_back({items[a], -1, weight});
            for (std::size_t b = a + 1; b < count; ++b)
                out.push_back({items[a], items[b], weight + problem.items[items[b]].weight});
        }
    }

    static std::size_t count(const Part& part) {
        return static_cast<std::size_t>(part.first >= 0) +
               static_cast<std::size_t>(part.second >= 0);
    }

    // Whether two parts of equal weight consist of the same weights.
    static bool sameWeights(const BinPackingProblem& problem, const Part& a, const Part& b) {
        if (a.first < 0 || b.first < 0) return true;         // weights are positive: both are empty
        if ((a.second < 0) != (b.second < 0)) return false;  // one item for two
        if (a.second < 0) return true;
        const std::int64_t weight = problem.items[a.first].weight;
        return weight == problem.items[b.first].weight || weight == problem.items[b.second].weight;
    }

    int candidates_;

    // Scratch, reused across moves.
    std::vector<std::int64_t> load_;
    std::vector<std::vector<int>> members_;   // per bin
    std::vector<Candidate> used_;             // [0] the first bin, then the partners drawn
    std::vector<Part> give_;                  // the first bin's parts
    std::vector<Part> take_;                  // a partner's parts
    std::vector<std::pair<int, int>> moved_;  // (item, bin before the move)
};

}  // namespace bp

#endif  // BP_MOVE_CUSTOM_TRADE_MOVE_HPP
