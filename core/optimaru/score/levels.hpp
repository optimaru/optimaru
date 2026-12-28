// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_LEVELS_HPP
#define OPTIMARU_SCORE_LEVELS_HPP

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

#include "optimaru/score/score.hpp"

namespace optimaru {

// Every constraint scores on one level; hard dominates medium, medium dominates soft. The engine
// compares two levels (Score), so a domain with a medium level declares how it folds into them
// (MediumFold below).
//
// Weights are in units of their level, whatever the fold is: at weight 1 a raw unit costs one hard,
// medium or soft unit.
enum class Level : std::uint8_t { Hard, Medium, Soft };

// The spelling clients see, in constraint_info() and constraint_costs().
inline const char* level_name(Level level) {
    switch (level) {
        case Level::Hard:
            return "hard";
        case Level::Medium:
            return "medium";
        case Level::Soft:
            return "soft";
    }
    return "soft";
}

// The range of a score. The hard level is an int64 and the soft level a double. Two rules, which
// the Python mirror in _constraint.py applies too:
//
//   1. One contribution (one unit of one constraint, or a global's total, after weight and
//      exponent)
//      must be finite, and below kMaxHardContribution = 2^62 (about 4.6e18) where it lands in the
//      hard level. Otherwise the objective throws ContributionOverflowError naming the constraint
//      (OverflowError in Python).
//   2. The hard TOTAL, and a below_hard fold, is summed exactly (HardTotal) and saturates at
//      +-kHardScoreLimit (INT64_MAX) instead of wrapping, so a huge penalty never looks feasible.
//      Saturated scores tie.
inline constexpr double kMaxHardContribution = 4611686018427387904.0;  // 2^62
inline constexpr std::int64_t kHardScoreLimit = std::numeric_limits<std::int64_t>::max();

namespace detail {

// Portable checked int64 arithmetic. `out` receives the wrapped two's-complement result either way.
inline bool add_overflows(std::int64_t a, std::int64_t b, std::int64_t& out) {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_add_overflow(a, b, &out);
#else
    out = static_cast<std::int64_t>(static_cast<std::uint64_t>(a) + static_cast<std::uint64_t>(b));
    return (b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) ||
           (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b);
#endif
}

inline bool mul_overflows(std::int64_t a, std::int64_t b, std::int64_t& out) {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_mul_overflow(a, b, &out);
#else
    constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
    constexpr std::int64_t kMin = std::numeric_limits<std::int64_t>::min();
    out = static_cast<std::int64_t>(static_cast<std::uint64_t>(a) * static_cast<std::uint64_t>(b));
    if (a == 0 || b == 0) return false;
    if (a > 0) return b > 0 ? a > kMax / b : b < kMin / a;
    return b > 0 ? a < kMin / b : b < kMax / a;
#endif
}

inline std::int64_t clamp_to_limit(std::int64_t value) {
    return value < -kHardScoreLimit ? -kHardScoreLimit : value;
}

}  // namespace detail

// Rule 1's exception. constraint() is the registry name, value() the contribution;
// beyond_hard_limit() is true for a finite one of 2^62 or more, false for a non-finite one. The
// Python bindings raise OverflowError with message(...), which must stay word for word the text of
// _constraint.py _contribution / _round_hard.
class ContributionOverflowError : public std::overflow_error {
public:
    ContributionOverflowError(std::string constraint, double value, bool beyond_hard_limit)
        : std::overflow_error(message(constraint, shown(value), beyond_hard_limit)),
          constraint_(std::move(constraint)),
          value_(value),
          beyond_hard_limit_(beyond_hard_limit) {}

    const std::string& constraint() const noexcept { return constraint_; }
    double value() const noexcept { return value_; }
    bool beyond_hard_limit() const noexcept { return beyond_hard_limit_; }

    // The text for a constraint and a contribution as the caller's layer spells them.
    static std::string message(const std::string& constraint, const std::string& value,
                               bool beyond_hard_limit) {
        if (beyond_hard_limit) {
            return "constraint '" + constraint + "': a hard contribution of " + value +
                   " exceeds the engine's limit of 2**62 (about 4.6e18) per unit; lower its "
                   "weight or exponent";
        }
        return "constraint '" + constraint +
               "': its contribution weight * cost^exponent is not finite (" + value +
               "); lower its weight or exponent";
    }

private:
    static std::string shown(double value) {
        char text[48];
        std::snprintf(text, sizeof text, "%.17g", value);
        return text;
    }

    std::string constraint_;
    double value_;
    bool beyond_hard_limit_;
};

// Throws rule 1's exception. A non-finite value is reported as not finite on every level.
[[noreturn]] inline void throw_contribution_overflow(const std::string& constraint, double value,
                                                     bool hard_level) {
    throw ContributionOverflowError(constraint, value, hard_level && std::isfinite(value));
}

// A hard (or below_hard medium) contribution after rule 1's check, rounded half away from zero.
inline long long round_hard_contribution(double value, const std::string& constraint) {
    if (!(std::fabs(value) < kMaxHardContribution)) {
        throw_contribution_overflow(constraint, value, /*hard_level=*/true);
    }
    return std::llround(value);
}

// A soft (or into_soft medium) contribution, after rule 1's finiteness check.
inline double checked_soft_contribution(double value, const std::string& constraint) {
    if (!std::isfinite(value)) throw_contribution_overflow(constraint, value, /*hard_level=*/false);
    return value;
}

// Turns -0.0 into +0.0, so that a penalty-free score prints "0soft". Pass the final soft and medium
// level through this: GCC at -O2 compiles even `0.0 - static_cast<double>(n)` into a plain
// negation.
inline double without_negative_zero(double value) { return value == 0.0 ? 0.0 : value; }

// A double total as an int64 level, rounded half away from zero; std::overflow_error when it does
// not fit.
inline std::int64_t round_score_level(double value, const char* level) {
    if (!(std::fabs(value) < 0x1p63)) {
        char shown[48];
        std::snprintf(shown, sizeof shown, "%.17g", value);
        throw std::overflow_error(std::string("the ") + level + " score " + shown +
                                  " does not fit this domain's int64 Score; lower the weights "
                                  "or exponents");
    }
    return std::llround(value);
}

// On a level of a target score: "no floor on this level", so that the levels above decide alone
// (to_engine_score_limit in hard_medium_soft_score.hpp).
inline constexpr std::int64_t kNoLevelFloor = std::numeric_limits<std::int64_t>::min();

// An exact hard sum that cannot wrap (rule 2): the true value is lo + wraps * 2^64, so additions
// and subtractions stay exact and reversible. saturated() clamps it to +-kHardScoreLimit.
class HardTotal {
public:
    constexpr HardTotal() = default;
    constexpr explicit HardTotal(std::int64_t value) : lo_(value) {}

    // x must not be INT64_MIN.
    void add(std::int64_t x) {
        std::int64_t sum;
        if (detail::add_overflows(lo_, x, sum)) wraps_ += x > 0 ? 1 : -1;
        lo_ = sum;
    }
    void add(const HardTotal& other) {
        add(other.lo_);
        wraps_ += other.wraps_;
    }
    void subtract(std::int64_t x) { add(-x); }

    bool is_zero() const { return lo_ == 0 && wraps_ == 0; }
    bool positive() const { return wraps_ > 0 || (wraps_ == 0 && lo_ > 0); }
    // The exact value fits an int64 (and is that int64).
    bool fits() const { return wraps_ == 0; }
    std::int64_t low() const { return lo_; }
    double approx() const {
        return static_cast<double>(lo_) + static_cast<double>(wraps_) * 0x1p64;
    }
    std::int64_t saturated() const {
        if (wraps_ > 0) return kHardScoreLimit;
        if (wraps_ < 0) return -kHardScoreLimit;
        return detail::clamp_to_limit(lo_);
    }

    bool operator==(const HardTotal& o) const { return lo_ == o.lo_ && wraps_ == o.wraps_; }
    bool operator!=(const HardTotal& o) const { return !(*this == o); }

private:
    std::int64_t lo_ = 0;
    std::int64_t wraps_ = 0;
};

// hard * unit + round(medium), exact when it fits, else saturated (rule 2). Works for penalty sums
// and for score levels.
inline std::int64_t fold_below_hard_saturating(const HardTotal& hard, double medium,
                                               std::int64_t unit) {
    std::int64_t scaled = 0;
    std::int64_t total = 0;
    if (hard.fits() && !detail::mul_overflows(hard.low(), unit, scaled) &&
        std::fabs(medium) < 0x1p63 &&
        !detail::add_overflows(scaled, static_cast<std::int64_t>(std::llround(medium)), total)) {
        return detail::clamp_to_limit(total);
    }
    const double approx = hard.approx() * static_cast<double>(unit) + medium;
    return approx > 0.0 ? kHardScoreLimit : (approx < 0.0 ? -kHardScoreLimit : 0);
}

// How a domain packs its medium level into Score.
//   none()                no medium level (the default); a Level::Medium constraint throws at reset
//   into_soft(unit)       engine.soft = medium * unit + soft
//   below_hard(hardUnit)  engine.hard = hard * hardUnit + medium, medium rounded per unit like
//   hard.
//                         Hard penalties above about 9.2e18 / hardUnit saturate, and a medium
//                         weight
//                         of hardUnit or more reaches into the hard level's digits.
//
// A domain declares its fold once, in domain.hpp, and registers it for its solution type, so that
// both kinds of objective use the same constant:
//
//   constexpr optimaru::MediumFold kMediumFold = optimaru::MediumFold::into_soft(1000000000LL);
//   using Score = optimaru::HardMediumSoftScore;   // hard_medium_soft_score.hpp
//   inline optimaru::Score toEngineScore(const Score& s) {
//       return optimaru::to_engine_score(kMediumFold, s);
//   }
//   ...
//   template <> struct optimaru::MediumFoldOf<vrp::VrpSolution> {
//       static constexpr optimaru::MediumFold value = vrp::kMediumFold;
//   };
struct MediumFold {
    enum class Kind : std::uint8_t { None, IntoSoft, BelowHard };
    Kind kind = Kind::None;
    // IntoSoft: soft units per medium unit. BelowHard: medium units per hard unit (a whole number).
    double unit = 0.0;

    static constexpr MediumFold none() { return MediumFold{Kind::None, 0.0}; }
    static constexpr MediumFold into_soft(double soft_per_medium) {
        return soft_per_medium > 0.0
                       ? MediumFold{Kind::IntoSoft, soft_per_medium}
                       : throw std::invalid_argument("MediumFold::intoSoft needs a positive unit");
    }
    static constexpr MediumFold below_hard(std::int64_t medium_per_hard) {
        return medium_per_hard > 0
                       ? MediumFold{Kind::BelowHard, static_cast<double>(medium_per_hard)}
                       : throw std::invalid_argument("MediumFold::belowHard needs a positive unit");
    }

    constexpr bool has_medium() const { return kind != Kind::None; }
    // BelowHard: each unit's medium contribution is rounded like a hard one.
    constexpr bool rounds_medium() const { return kind == Kind::BelowHard; }
    // Whether `level` counts toward the engine's hard score: hard, and medium under BelowHard. Such
    // a level refuses rewards and the literal offset formula, so that hard 0 means no violation.
    constexpr bool counts_toward_hard(Level level) const {
        return level == Level::Hard || (level == Level::Medium && rounds_medium());
    }

    // Three score levels (penalties negative) to the engine's two, with the arithmetic the
    // decomposed objective uses.
    Score to_engine(std::int64_t hard, double medium, double soft) const {
        switch (kind) {
            case Kind::IntoSoft:
                return {hard, without_negative_zero(soft + medium * unit)};
            case Kind::BelowHard:
                // Saturating (see "The range of a score" above).
                return {fold_below_hard_saturating(HardTotal(hard), medium,
                                                   static_cast<std::int64_t>(unit)),
                        without_negative_zero(soft)};
            case Kind::None:
                break;
        }
        if (medium != 0.0) {
            throw std::logic_error("a medium score on a domain without a medium fold");
        }
        return {hard, without_negative_zero(soft)};
    }
};

// The medium fold of a solution type; a domain with a medium level specializes it (see above).
template <typename Solution>
struct MediumFoldOf {
    static constexpr MediumFold value = MediumFold::none();
};

// The soft level of an engine score of `Solution`, without the medium level an into_soft fold
// packed into it. Exact for whole-number levels of the same sign with the soft one smaller than the
// unit.
template <typename Solution>
double unfolded_soft(const Score& score) {
    constexpr MediumFold fold = MediumFoldOf<Solution>::value;
    return fold.kind == MediumFold::Kind::IntoSoft ? std::fmod(score.soft, fold.unit) : score.soft;
}

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_LEVELS_HPP
