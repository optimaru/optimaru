#ifndef CS_SCORE_CONSTRAINT_AUDIENCE_TYPE_THEME_TRACK_CONFLICT_COST_HPP
#define CS_SCORE_CONSTRAINT_AUDIENCE_TYPE_THEME_TRACK_CONFLICT_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Two overlapping talks sharing both a theme track and an audience type. Raw cost = shared themes x
// shared audience types x overlap minutes per pair.
struct AudienceTypeThemeTrackConflictCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit AudienceTypeThemeTrackConflictCost(double weight = kDefaultWeight)
        : BreakdownConstraint("audienceTypeThemeTrackConflictCost", weight, kDefaultLevel,
                              &Breakdown::audienceTypeThemeTrackConflictCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_AUDIENCE_TYPE_THEME_TRACK_CONFLICT_COST_HPP
