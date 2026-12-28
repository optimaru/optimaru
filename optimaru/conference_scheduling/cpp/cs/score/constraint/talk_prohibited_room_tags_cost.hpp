#ifndef CS_SCORE_CONSTRAINT_TALK_PROHIBITED_ROOM_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_TALK_PROHIBITED_ROOM_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a talk prohibits that the room has. Raw cost = such tags x slot duration, per talk.
struct TalkProhibitedRoomTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TalkProhibitedRoomTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("talkProhibitedRoomTagsCost", weight, kDefaultLevel,
                              &Breakdown::talkProhibitedRoomTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_TALK_PROHIBITED_ROOM_TAGS_COST_HPP
