#ifndef CS_SCORE_CONSTRAINT_SPEAKER_MAKESPAN_COST_HPP
#define CS_SCORE_CONSTRAINT_SPEAKER_MAKESPAN_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Speakers whose talks span more than two days. Raw cost = (last day - first day - 1) x 480 minutes
// per such speaker.
struct SpeakerMakespanCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 20.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit SpeakerMakespanCost(double weight = kDefaultWeight)
        : BreakdownConstraint("speakerMakespanCost", weight, kDefaultLevel,
                              &Breakdown::speakerMakespanCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_SPEAKER_MAKESPAN_COST_HPP
