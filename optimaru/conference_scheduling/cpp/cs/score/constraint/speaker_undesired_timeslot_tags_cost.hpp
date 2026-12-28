#ifndef CS_SCORE_CONSTRAINT_SPEAKER_UNDESIRED_TIMESLOT_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_SPEAKER_UNDESIRED_TIMESLOT_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a speaker would rather avoid that the timeslot has. Raw cost = such tags x slot duration,
// per speaker of each talk.
struct SpeakerUndesiredTimeslotTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 20.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit SpeakerUndesiredTimeslotTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("speakerUndesiredTimeslotTagsCost", weight, kDefaultLevel,
                              &Breakdown::speakerUndesiredTimeslotTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_SPEAKER_UNDESIRED_TIMESLOT_TAGS_COST_HPP
