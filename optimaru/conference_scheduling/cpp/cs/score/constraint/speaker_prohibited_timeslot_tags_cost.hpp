#ifndef CS_SCORE_CONSTRAINT_SPEAKER_PROHIBITED_TIMESLOT_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_SPEAKER_PROHIBITED_TIMESLOT_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a speaker prohibits that the timeslot has. Raw cost = such tags x slot duration, per speaker
// of each talk.
struct SpeakerProhibitedTimeslotTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit SpeakerProhibitedTimeslotTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("speakerProhibitedTimeslotTagsCost", weight, kDefaultLevel,
                              &Breakdown::speakerProhibitedTimeslotTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_SPEAKER_PROHIBITED_TIMESLOT_TAGS_COST_HPP
