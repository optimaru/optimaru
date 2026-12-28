#ifndef CS_SCORE_CONSTRAINT_SPEAKER_REQUIRED_TIMESLOT_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_SPEAKER_REQUIRED_TIMESLOT_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a speaker requires that the timeslot lacks. Raw cost = such tags x slot duration, per
// speaker of each talk.
struct SpeakerRequiredTimeslotTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit SpeakerRequiredTimeslotTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("speakerRequiredTimeslotTagsCost", weight, kDefaultLevel,
                              &Breakdown::speakerRequiredTimeslotTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_SPEAKER_REQUIRED_TIMESLOT_TAGS_COST_HPP
