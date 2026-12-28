#ifndef CS_SCORE_CONSTRAINT_THEME_TRACK_ROOM_CHANGE_COST_HPP
#define CS_SCORE_CONSTRAINT_THEME_TRACK_ROOM_CHANGE_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Two talks of one theme track on the same day in different rooms. Raw cost = shared themes x both
// durations per pair.
struct ThemeTrackRoomChangeCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit ThemeTrackRoomChangeCost(double weight = kDefaultWeight)
        : BreakdownConstraint("themeTrackRoomChangeCost", weight, kDefaultLevel,
                              &Breakdown::themeTrackRoomChangeCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_THEME_TRACK_ROOM_CHANGE_COST_HPP
