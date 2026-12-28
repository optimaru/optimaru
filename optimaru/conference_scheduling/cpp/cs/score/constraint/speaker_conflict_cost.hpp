#ifndef CS_SCORE_CONSTRAINT_SPEAKER_CONFLICT_COST_HPP
#define CS_SCORE_CONSTRAINT_SPEAKER_CONFLICT_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Two overlapping talks sharing a speaker. Raw cost = shared speakers x overlap minutes per pair.
struct SpeakerConflictCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit SpeakerConflictCost(double weight = kDefaultWeight)
        : BreakdownConstraint("speakerConflictCost", weight, kDefaultLevel,
                              &Breakdown::speakerConflictCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_SPEAKER_CONFLICT_COST_HPP
