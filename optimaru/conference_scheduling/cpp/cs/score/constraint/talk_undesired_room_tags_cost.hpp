#ifndef CS_SCORE_CONSTRAINT_TALK_UNDESIRED_ROOM_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_TALK_UNDESIRED_ROOM_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a talk would rather avoid that the room has. Raw cost = such tags x slot duration, per talk.
struct TalkUndesiredRoomTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 20.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit TalkUndesiredRoomTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("talkUndesiredRoomTagsCost", weight, kDefaultLevel,
                              &Breakdown::talkUndesiredRoomTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_TALK_UNDESIRED_ROOM_TAGS_COST_HPP
