#ifndef CS_SCORE_CONSTRAINT_THEME_TRACK_CONFLICT_COST_HPP
#define CS_SCORE_CONSTRAINT_THEME_TRACK_CONFLICT_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Two overlapping talks of the same theme track. Raw cost = shared themes x overlap minutes per
// pair.
struct ThemeTrackConflictCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit ThemeTrackConflictCost(double weight = kDefaultWeight)
        : BreakdownConstraint("themeTrackConflictCost", weight, kDefaultLevel,
                              &Breakdown::themeTrackConflictCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_THEME_TRACK_CONFLICT_COST_HPP
