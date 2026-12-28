#ifndef CS_SCORE_CONSTRAINT_SPEAKER_PREFERRED_TIMESLOT_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_SPEAKER_PREFERRED_TIMESLOT_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a speaker prefers that the timeslot lacks. Raw cost = such tags x slot duration, per speaker
// of each talk.
struct SpeakerPreferredTimeslotTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 20.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit SpeakerPreferredTimeslotTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("speakerPreferredTimeslotTagsCost", weight, kDefaultLevel,
                              &Breakdown::speakerPreferredTimeslotTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_SPEAKER_PREFERRED_TIMESLOT_TAGS_COST_HPP
