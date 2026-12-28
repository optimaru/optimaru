// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_HARD_MEDIUM_SOFT_SCORE_HPP
#define OPTIMARU_SCORE_HARD_MEDIUM_SOFT_SCORE_HPP

#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

#include "optimaru/score/levels.hpp"
#include "optimaru/score/score.hpp"

namespace optimaru {

// A three-level score with whole-number levels, for a use case with a medium level. Higher is
// better; hard dominates medium, medium dominates soft. Feasible when hard >= 0.
//
// The engine searches on the two-level Score, so a use case declares how its medium level folds
// into it (MediumFold, levels.hpp) and converts with the functions below:
//
//   using Score = optimaru::HardMediumSoftScore;
//   constexpr optimaru::MediumFold kMediumFold = optimaru::MediumFold::into_soft(1e9);
//
//   optimaru::Score engine = optimaru::to_engine_score(kMediumFold, score);
//   Score reported = optimaru::from_engine_score(kMediumFold, engine);
struct HardMediumSoftScore {
    std::int64_t hard = 0;
    std::int64_t medium = 0;
    std::int64_t soft = 0;

    bool feasible() const { return hard >= 0; }

    // Above every score: as a target, it is never reached.
    static HardMediumSoftScore unreachable() {
        constexpr std::int64_t max = std::numeric_limits<std::int64_t>::max();
        return {max, max, max};
    }

    bool operator<(const HardMediumSoftScore& o) const {
        if (hard != o.hard) return hard < o.hard;
        if (medium != o.medium) return medium < o.medium;
        return soft < o.soft;
    }
    bool operator>(const HardMediumSoftScore& o) const { return o < *this; }
    bool operator<=(const HardMediumSoftScore& o) const { return !(o < *this); }
    bool operator>=(const HardMediumSoftScore& o) const { return !(*this < o); }
    bool operator==(const HardMediumSoftScore& o) const {
        return hard == o.hard && medium == o.medium && soft == o.soft;
    }

    // "<hard>hard/<medium>medium/<soft>soft".
    std::string str() const {
        return std::to_string(hard) + "hard/" + std::to_string(medium) + "medium/" +
               std::to_string(soft) + "soft";
    }
};

// The engine score under an into_soft fold: soft + medium * unit. Exact while the levels are whole
// numbers and the sum stays below 2^53.
inline Score to_engine_score(const MediumFold& fold, const HardMediumSoftScore& score) {
    return fold.to_engine(score.hard, static_cast<double>(score.medium),
                          static_cast<double>(score.soft));
}

// A target score in engine terms. kNoLevelFloor (levels.hpp) on the medium or soft level makes the
// engine's soft limit -inf, so that only the hard level counts: {0, kNoLevelFloor, kNoLevelFloor}
// stops at the first feasible solution. Any other limit folds like a score.
inline Score to_engine_score_limit(const MediumFold& fold, const HardMediumSoftScore& limit) {
    if (limit.medium == kNoLevelFloor || limit.soft == kNoLevelFloor) {
        return {limit.hard, -std::numeric_limits<double>::infinity()};
    }
    return to_engine_score(fold, limit);
}

// The inverse of to_engine_score, for an into_soft fold with a whole-number unit of at most 2^53
// (any other fold is a std::logic_error). Exact when medium and soft are whole numbers of the same
// sign, as penalties are, with |soft| below the unit.
inline HardMediumSoftScore from_engine_score(const MediumFold& fold, const Score& engine) {
    if (fold.kind != MediumFold::Kind::IntoSoft || fold.unit != std::floor(fold.unit) ||
        fold.unit > 0x1p53) {
        throw std::logic_error(
                "from_engine_score needs an into_soft fold with a whole-number unit up to 2^53");
    }
    const auto unit = static_cast<std::int64_t>(fold.unit);
    const std::int64_t combined = round_score_level(engine.soft, "soft");
    return {engine.hard, combined / unit, combined % unit};
}

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_HARD_MEDIUM_SOFT_SCORE_HPP
