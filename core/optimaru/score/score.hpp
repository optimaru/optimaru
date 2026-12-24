// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_SCORE_HPP
#define OPTIMARU_SCORE_SCORE_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>

namespace optimaru {

// A two-level score: an integer hard level and a decimal soft level. Hard
// penalties are whole numbers (counts, minutes); soft may carry a fractional
// part (e.g. a load-balance unfairness), so it is a double. Higher is better
// and hard dominates soft: scores compare lexicographically. A solution is
// feasible when hard >= 0.
struct Score {
    std::int64_t hard = 0;
    double soft = 0.0;

    bool feasible() const { return hard >= 0; }

    // Above every score: as a target, it is never reached.
    static Score unreachable() {
        return {std::numeric_limits<std::int64_t>::max(), std::numeric_limits<double>::infinity()};
    }

    bool operator<(const Score& o) const {
        if (hard != o.hard) return hard < o.hard;
        return soft < o.soft;
    }
    bool operator>(const Score& o) const { return o < *this; }
    bool operator<=(const Score& o) const { return !(o < *this); }
    bool operator>=(const Score& o) const { return !(*this < o); }
    bool operator==(const Score& o) const { return hard == o.hard && soft == o.soft; }

    // "<hard>hard/<soft>soft", soft printed as an integer when whole and
    // otherwise with up to 6 decimals, trailing zeros trimmed.
    std::string str() const {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.6f", soft);
        std::string s(buf);
        if (s.find('.') != std::string::npos) {
            s.erase(s.find_last_not_of('0') + 1);
            if (!s.empty() && s.back() == '.') s.pop_back();
        }
        return std::to_string(hard) + "hard/" + s + "soft";
    }
};

// Whether every score is re-derived from scratch and compared with the
// incremental one. ScoreChecks::Full recomputes after every scored move
// (objective rebuilt, then scored) and throws ScoreMismatchError on a
// difference, which catches a buggy objective. Orders of magnitude slower:
// for debugging only.
enum class ScoreChecks { Off, Full };

// Does an incremental (or previewed) score agree with the full recompute?
// The one definition every check uses: hard exact, soft within
// floating-point noise of the packed medium/soft value: 1e-6, or a relative
// 1e-12 for large soft values, where a sum taken in another order differs by
// a few units in the last place (one is about 2.4e-7 at 2e9) and the absolute
// bound alone flagged a correct objective.
//
// A sum rounds by the size of what is added, not of what is left: costs of
// +200.1 and -200.1 medium leave 1e-14, which the fold turns into 1e-5 soft
// next to a total of 0. `magnitude` is the size of the contributions the soft
// value was summed from (Objective::soft_magnitude; 0 = nothing that rounds),
// and a relative 1e-13 of it is noise too: a rule of thumb (450 roundings all
// one way), not a bound for any number of terms. The levels are one number by
// then, so large fractional medium costs also hide a small error of the soft
// level: 0.04 at 400 medium units and a fold of 1e9.
inline bool scores_agree(const Score& incremental, const Score& full, double magnitude = 0.0) {
    const double scale = std::max(std::fabs(incremental.soft), std::fabs(full.soft));
    const double noise = std::max({1e-6, 1e-12 * scale, 1e-13 * magnitude});
    return incremental.hard == full.hard && std::fabs(incremental.soft - full.soft) <= noise;
}

// Is `candidate` better than `current` by more than floating-point noise? What a
// descent that goes on until nothing improves must ask instead of `>`: a cost
// computed from a set of points (the radius of an enclosing circle) can differ in
// its last digits with the order they are read in, so with `>` a move that only
// reorders a route gains 1e-11, its reverse gains it back, and the descent goes
// round in circles. The bound is 1e-9, or a relative 1e-14 (some 45 units in the
// last place, the rounding that a sum over many routes gathers) of the packed
// medium/soft value. While that value holds a large medium part the bound grows with
// it: at 1e14 a soft gain below 1 is taken for noise.
inline bool improves(const Score& candidate, const Score& current) {
    if (candidate.hard != current.hard) return candidate.hard > current.hard;
    const double noise = std::max(1e-9, 1e-14 * std::fabs(current.soft));
    return candidate.soft - current.soft > noise;
}

// `writer`: the caller's move or repair in whose step it showed, if it did in
// one ("move my_move"). The objective is wrong then, or the writer has written
// past the Editor, which the objective does not hear of.
class ScoreMismatchError : public std::runtime_error {
public:
    ScoreMismatchError(const Score& incremental, const Score& full, const std::string& writer = "")
        : std::runtime_error("Score corruption: incremental score " + incremental.str() +
                             " != full recompute " + full.str() +
                             (writer.empty() ? ""
                                             : " in a step of the " + writer +
                                                       ": it wrote past ctx.editor, or the "
                                                       "objective's update for what it wrote "
                                                       "is wrong")) {}
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_SCORE_HPP
