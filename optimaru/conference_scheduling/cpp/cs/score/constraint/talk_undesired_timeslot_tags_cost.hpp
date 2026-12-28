#ifndef CS_SCORE_CONSTRAINT_TALK_UNDESIRED_TIMESLOT_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_TALK_UNDESIRED_TIMESLOT_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a talk would rather avoid that the timeslot has. Raw cost = such tags x slot duration, per
// talk.
struct TalkUndesiredTimeslotTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 20.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit TalkUndesiredTimeslotTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("talkUndesiredTimeslotTagsCost", weight, kDefaultLevel,
                              &Breakdown::talkUndesiredTimeslotTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_TALK_UNDESIRED_TIMESLOT_TAGS_COST_HPP
