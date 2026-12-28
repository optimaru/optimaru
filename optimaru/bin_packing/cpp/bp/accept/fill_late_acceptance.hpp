#ifndef BP_ACCEPT_FILL_LATE_ACCEPTANCE_HPP
#define BP_ACCEPT_FILL_LATE_ACCEPTANCE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

#include "bp/model/domain.hpp"
#include "optimaru/accept/acceptor.hpp"

namespace bp {

// Late acceptance that tells equal scores apart. usedBinsCost counts bins, so most steps keep the
// score, and plain late acceptance takes them all: the packing drifts, while a bin closes only once
// the others have taken up its whole load.
//
// The fill of a packing is the sum of its squared bin loads (each counted up to the capacity); the
// higher it is, the more weight is in full bins. A step that keeps the score is taken when it does
// not lower the fill, and otherwise one time in kLosingTieOdds, so that the search can take a full
// bin apart again. Other steps are judged by late acceptance alone. The fill is no part of the
// score. kLosingTieOdds was tuned on Falkenauer's triplets at 10 s: 4 and 8 do the same;
// never, 1 in 2 and 1 in 16 or less end above the capacity bound more often.
//
// accepts() reads the move from the solution, so it needs the assignment shape, where the engine
// applies a candidate before it asks. It updates its own copy of the bins and takes that back when
// it refuses. The copy is rebuilt every n steps, in case a move reported fewer items than it moved.
//
// The fill is exact while n * capacity^2 < 2^62. Above that, loads are counted in units of 2^shift,
// the smallest shift that keeps the sum in an int64.
class FillLateAcceptance final : public optimaru::Acceptor {
public:
    static constexpr std::uint64_t kLosingTieOdds = 8;
    static_assert((kLosingTieOdds & (kLosingTieOdds - 1)) == 0,
                  "a power of two, so that rng() % kLosingTieOdds has no bias");

    // `live` is the solution the engine searches in place; it must outlive the acceptor.
    FillLateAcceptance(std::size_t historyLength, const Score& initialScore,
                       const BinPackingProblem& live)
        : live_(live), history_(std::max<std::size_t>(historyLength, 1), initialScore) {
        const double n = static_cast<double>(std::max<std::size_t>(live.items.size(), 1));
        auto overflows = [&] {
            const double unit = static_cast<double>(live_.binCapacity >> shift_);
            return unit * unit * n >= 0x1p62;
        };
        while (overflows()) ++shift_;
        rebuild();
    }

    bool accepts(const Score& candidate, const Score& current, const Score& /*best*/,
                 const int* moveEntities, int moveEntityCount, double /*progress*/,
                 std::mt19937_64& rng) override {
        const std::int64_t before = fill_;
        moved_.clear();
        for (int m = 0; m < moveEntityCount; ++m) {
            const int item = moveEntities[m];
            const int now = live_.items[item].bin;
            if (now == bin_[item]) continue;
            moved_.push_back({item, bin_[item]});
            place(item, now);
        }
        const bool accepted = candidate == current
                                      ? fill_ >= before || rng() % kLosingTieOdds == 0
                                      : candidate > current || candidate >= history_[pos_];
        if (!accepted) {
            for (auto move = moved_.rbegin(); move != moved_.rend(); ++move)
                place(move->first, move->second);
        }
        return accepted;
    }

    void on_step_end(const Score& current) override {
        if (++stepsSinceRebuild_ >= bin_.size()) rebuild();
        history_[pos_] = current;
        pos_ = (pos_ + 1) % history_.size();
    }

    std::int64_t fill() const { return fill_; }

private:
    std::int64_t squared(std::int64_t load) const {
        const std::int64_t counted = std::min(load, live_.binCapacity) >> shift_;
        return counted * counted;
    }

    void add(int bin, std::int64_t weight) {
        fill_ -= squared(load_[bin]);
        load_[bin] += weight;
        fill_ += squared(load_[bin]);
    }

    // Moves the item in the copy (-1 = no bin).
    void place(int item, int bin) {
        const std::int64_t weight = live_.items[item].weight;
        if (bin_[item] >= 0) add(bin_[item], -weight);
        if (bin >= 0) add(bin, weight);
        bin_[item] = bin;
    }

    void rebuild() {
        const std::size_t n = live_.items.size();
        bin_.assign(n, -1);
        load_.assign(n, 0);
        fill_ = 0;
        for (std::size_t i = 0; i < n; ++i) place(static_cast<int>(i), live_.items[i].bin);
        stepsSinceRebuild_ = 0;
    }

    const BinPackingProblem& live_;
    std::vector<Score> history_;
    std::size_t pos_ = 0;
    int shift_ = 0;
    std::vector<int> bin_;            // per item, as of the last step
    std::vector<std::int64_t> load_;  // per bin
    std::int64_t fill_ = 0;
    std::size_t stepsSinceRebuild_ = 0;
    std::vector<std::pair<int, int>> moved_;  // (item, bin before) of the candidate
};

}  // namespace bp

#endif  // BP_ACCEPT_FILL_LATE_ACCEPTANCE_HPP
