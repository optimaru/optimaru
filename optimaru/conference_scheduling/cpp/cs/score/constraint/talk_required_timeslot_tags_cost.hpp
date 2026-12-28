#ifndef CS_SCORE_CONSTRAINT_TALK_REQUIRED_TIMESLOT_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_TALK_REQUIRED_TIMESLOT_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a talk requires that the timeslot lacks. Raw cost = such tags x slot duration, per talk.
struct TalkRequiredTimeslotTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TalkRequiredTimeslotTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("talkRequiredTimeslotTagsCost", weight, kDefaultLevel,
                              &Breakdown::talkRequiredTimeslotTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_TALK_REQUIRED_TIMESLOT_TAGS_COST_HPP
