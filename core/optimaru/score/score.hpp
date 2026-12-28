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

// A two-level score: whole-number hard penalties and a soft level that may be fractional. Higher is
// better, and hard dominates soft. Feasible when hard >= 0.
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

    // "<hard>hard/<soft>soft", soft with up to 6 decimals, trailing zeros trimmed.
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

// ScoreChecks::Full rebuilds the objective after every scored move and throws ScoreMismatchError
// when the incremental score differs. Orders of magnitude slower: for finding a buggy objective.
enum class ScoreChecks { Off, Full };

// Whether an incremental (or previewed) score agrees with the full recompute; every check uses
// this. Hard must be equal, soft within 1e-6 or a relative 1e-12 of the packed medium/soft value,
// since a sum in another order differs in its last digits.
//
// `magnitude` is the size of the contributions the soft value was summed from
// (Objective::soft_magnitude): a relative 1e-13 of it is noise too, as when +200.1 and -200.1
// medium leave a residue. With large fractional medium costs this can hide a small error of the
// soft level.
inline bool scores_agree(const Score& incremental, const Score& full, double magnitude = 0.0) {
    const double scale = std::max(std::fabs(incremental.soft), std::fabs(full.soft));
    const double noise = std::max({1e-6, 1e-12 * scale, 1e-13 * magnitude});
    return incremental.hard == full.hard && std::fabs(incremental.soft - full.soft) <= noise;
}

// Whether `candidate` is better than `current` by more than rounding noise: 1e-9, or a relative
// 1e-14 of the packed medium/soft value. Use it instead of `>` in a descent that runs until nothing
// improves, or two moves that only reorder a sum can undo each other forever. At a packed value of
// 1e14 a soft gain below 1 counts as noise.
inline bool improves(const Score& candidate, const Score& current) {
    if (candidate.hard != current.hard) return candidate.hard > current.hard;
    const double noise = std::max(1e-9, 1e-14 * std::fabs(current.soft));
    return candidate.soft - current.soft > noise;
}

// `writer`: the caller's move or repair in whose step the mismatch showed, if any. Either the
// objective is wrong or the writer changed the solution without the Editor.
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
