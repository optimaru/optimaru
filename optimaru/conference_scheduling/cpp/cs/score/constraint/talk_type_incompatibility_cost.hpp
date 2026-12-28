#ifndef CS_SCORE_CONSTRAINT_TALK_TYPE_INCOMPATIBILITY_COST_HPP
#define CS_SCORE_CONSTRAINT_TALK_TYPE_INCOMPATIBILITY_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// A talk whose timeslot or room does not accept its talk type. The engine has one value range for
// all talks, so this is a cost. Raw cost = max(slot duration, 1) per talk for the timeslot, and
// again for the room.
struct TalkTypeIncompatibilityCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 100000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TalkTypeIncompatibilityCost(double weight = kDefaultWeight)
        : BreakdownConstraint("talkTypeIncompatibilityCost", weight, kDefaultLevel,
                              &Breakdown::talkTypeIncompatibilityCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_TALK_TYPE_INCOMPATIBILITY_COST_HPP
