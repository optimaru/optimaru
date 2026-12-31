// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_ACCEPT_HARD_PRICE_HPP
#define OPTIMARU_ACCEPT_HARD_PRICE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "optimaru/score/score.hpp"

namespace optimaru {

// What a hard point costs in soft ones while the search compares candidates
// (AcceptanceSettings::adaptive_penalty), so that it can pass through solutions that break a hard
// constraint. The price follows the candidates: it rises while fewer than half of them are feasible
// and falls while more are (Vidal, "Hybrid genetic search for the CVRP: Open-source implementation
// and SWAP* neighborhood", Computers & Operations Research 2022, adapts its penalties like this).
//
// Only comparisons inside the search are priced. The best solution is always chosen by the real
// score, hard before soft. Off until the search meets a feasible candidate that costs nothing on
// the medium level: before that, hard comes first as usual. One medium unit usually
// outweighs many hard points at their price, so a plan that has to leave visits out would break
// limits to serve them.
//
// What an acceptor remembers keeps the price of its time. That is on purpose: a step of the price
// is small, and a new acceptor at each would forget the search's history.
class HardPrice {
public:
    // Candidates between two changes of the price, and the changes.
    static constexpr int kWindow = 50;
    static constexpr double kRaise = 1.2;
    static constexpr double kLower = 0.87;
    static constexpr double kLeast = 1e-6;
    // The most, as a multiple of the price it began with. Without it a search that finds nothing
    // feasible would raise the price until a score overflows.
    static constexpr double kMost = 1e4;

    bool on() const { return price_ > 0.0; }
    double price() const { return price_; }

    Score priced(const Score& score) const {
        return on() ? Score{0, score.soft + price_ * static_cast<double>(score.hard)} : score;
    }

    // Reports a candidate; `soft` is its soft level without the medium one (unfolded_soft in
    // score/levels.hpp), of `items` entities or elements. The price begins at what one of them adds
    // to it. True when this turned the price on. (A soft level beyond the medium unit reads as a
    // medium cost here, and leaves the price off.)
    bool report(const Score& candidate, double soft, int items) {
        if (!on()) {
            if (!candidate.feasible() || candidate.soft != soft) return false;
            // 1 where the soft level says nothing yet.
            price_ = std::max(1.0, std::fabs(soft) / std::max(1, items));
            most_ = kMost * price_;
            return true;
        }
        ++seen_;
        if (candidate.feasible()) ++feasible_;
        if (seen_ == kWindow) {
            price_ =
                    std::clamp(price_ * (2 * feasible_ < kWindow ? kRaise : kLower), kLeast, most_);
            seen_ = feasible_ = 0;
        }
        return false;
    }

private:
    double price_ = 0.0;  // 0: off
    double most_ = 0.0;
    int seen_ = 0;
    int feasible_ = 0;
};

// `score` at the price, or as it is without one.
inline Score priced(const HardPrice* price, const Score& score) {
    return price != nullptr ? price->priced(score) : score;
}

}  // namespace optimaru

#endif  // OPTIMARU_ACCEPT_HARD_PRICE_HPP
