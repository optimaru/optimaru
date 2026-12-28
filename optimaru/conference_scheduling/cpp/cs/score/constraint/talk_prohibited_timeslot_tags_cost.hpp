#ifndef CS_SCORE_CONSTRAINT_TALK_PROHIBITED_TIMESLOT_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_TALK_PROHIBITED_TIMESLOT_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a talk prohibits that the timeslot has. Raw cost = such tags x slot duration, per talk.
struct TalkProhibitedTimeslotTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TalkProhibitedTimeslotTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("talkProhibitedTimeslotTagsCost", weight, kDefaultLevel,
                              &Breakdown::talkProhibitedTimeslotTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_TALK_PROHIBITED_TIMESLOT_TAGS_COST_HPP
