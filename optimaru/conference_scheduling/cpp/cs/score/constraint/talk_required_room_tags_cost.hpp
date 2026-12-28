#ifndef CS_SCORE_CONSTRAINT_TALK_REQUIRED_ROOM_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_TALK_REQUIRED_ROOM_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a talk requires that the room lacks. Raw cost = such tags x slot duration, per talk.
struct TalkRequiredRoomTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TalkRequiredRoomTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("talkRequiredRoomTagsCost", weight, kDefaultLevel,
                              &Breakdown::talkRequiredRoomTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_TALK_REQUIRED_ROOM_TAGS_COST_HPP
