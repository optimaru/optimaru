#ifndef CS_SCORE_CONSTRAINT_TALK_MUTUALLY_EXCLUSIVE_TALKS_TAGS_COST_HPP
#define CS_SCORE_CONSTRAINT_TALK_MUTUALLY_EXCLUSIVE_TALKS_TAGS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Two overlapping talks with the same mutually exclusive tag. Raw cost = shared tags x overlap
// minutes per pair.
struct TalkMutuallyExclusiveTalksTagsCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TalkMutuallyExclusiveTalksTagsCost(double weight = kDefaultWeight)
        : BreakdownConstraint("talkMutuallyExclusiveTalksTagsCost", weight, kDefaultLevel,
                              &Breakdown::talkMutuallyExclusiveTalksTagsCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_TALK_MUTUALLY_EXCLUSIVE_TALKS_TAGS_COST_HPP
