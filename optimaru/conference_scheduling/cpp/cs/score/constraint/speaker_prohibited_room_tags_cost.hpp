#ifndef CS_SCORE_CONSTRAINT_SPEAKER_PROHIBITED_ROOM_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_SPEAKER_PROHIBITED_ROOM_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a speaker prohibits that the room has. Raw cost = such tags x slot duration, per speaker of
// each talk.
struct SpeakerProhibitedRoomTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit SpeakerProhibitedRoomTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("speakerProhibitedRoomTagsCost", weight, kDefaultLevel,
                              &Breakdown::speakerProhibitedRoomTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_SPEAKER_PROHIBITED_ROOM_TAGS_COST_HPP
