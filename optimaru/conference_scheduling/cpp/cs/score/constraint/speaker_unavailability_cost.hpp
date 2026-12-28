#ifndef CS_SCORE_CONSTRAINT_SPEAKER_UNAVAILABILITY_COST_HPP
#define CS_SCORE_CONSTRAINT_SPEAKER_UNAVAILABILITY_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// A talk in a timeslot one of its speakers cannot attend. Raw cost = slot duration per unavailable
// speaker of each talk.
struct SpeakerUnavailabilityCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 100.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit SpeakerUnavailabilityCost(double weight = kDefaultWeight)
        : BreakdownConstraint("speakerUnavailabilityCost", weight, kDefaultLevel,
                              &Breakdown::speakerUnavailabilityCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_SPEAKER_UNAVAILABILITY_COST_HPP
