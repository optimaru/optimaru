#ifndef CS_SCORE_CONSTRAINT_TALK_PREFERRED_TIMESLOT_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_TALK_PREFERRED_TIMESLOT_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Tags a talk prefers that the timeslot lacks. Raw cost = such tags x slot duration, per talk.
struct TalkPreferredTimeslotTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 20.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit TalkPreferredTimeslotTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("talkPreferredTimeslotTagsCost", weight, kDefaultLevel,
                              &Breakdown::talkPreferredTimeslotTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_TALK_PREFERRED_TIMESLOT_TAGS_COST_HPP
