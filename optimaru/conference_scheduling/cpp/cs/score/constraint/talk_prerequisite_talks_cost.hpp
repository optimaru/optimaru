#ifndef CS_SCORE_CONSTRAINT_TALK_PREREQUISITE_TALKS_COST_HPP
#define CS_SCORE_CONSTRAINT_TALK_PREREQUISITE_TALKS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// A talk that starts before a prerequisite of it ends. Raw cost = both durations per such pair.
struct TalkPrerequisiteTalksCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TalkPrerequisiteTalksCost(double weight = kDefaultWeight)
        : BreakdownConstraint("talkPrerequisiteTalksCost", weight, kDefaultLevel,
                              &Breakdown::talkPrerequisiteTalksCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_TALK_PREREQUISITE_TALKS_COST_HPP
