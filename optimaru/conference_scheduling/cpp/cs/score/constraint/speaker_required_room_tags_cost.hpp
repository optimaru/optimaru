#ifndef CS_SCORE_CONSTRAINT_SPEAKER_REQUIRED_ROOM_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_SPEAKER_REQUIRED_ROOM_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a speaker requires that the room lacks. Raw cost = such tags x slot duration, per speaker of
// each talk.
struct SpeakerRequiredRoomTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit SpeakerRequiredRoomTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("speakerRequiredRoomTagsCost", weight, kDefaultLevel,
                              &Breakdown::speakerRequiredRoomTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_SPEAKER_REQUIRED_ROOM_TAGS_COST_HPP
