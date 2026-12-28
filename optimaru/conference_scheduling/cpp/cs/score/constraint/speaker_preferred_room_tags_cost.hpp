#ifndef CS_SCORE_CONSTRAINT_SPEAKER_PREFERRED_ROOM_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_SPEAKER_PREFERRED_ROOM_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a speaker prefers that the room lacks. Raw cost = such tags x slot duration, per speaker of
// each talk.
struct SpeakerPreferredRoomTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 20.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit SpeakerPreferredRoomTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("speakerPreferredRoomTagsCost", weight, kDefaultLevel,
                              &Breakdown::speakerPreferredRoomTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_SPEAKER_PREFERRED_ROOM_TAGS_COST_HPP
