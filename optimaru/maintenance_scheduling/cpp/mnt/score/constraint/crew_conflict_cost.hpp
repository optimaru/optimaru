#ifndef MNT_SCORE_CONSTRAINT_CREW_CONFLICT_COST_HPP
#define MNT_SCORE_CONSTRAINT_CREW_CONFLICT_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Calendar days two jobs of the same crew overlap:
//
//   cost = sum over (crew, day) of C(jobs that day, 2)
//
// Global, because two jobs of a crew can be in different (start date, crew) cells. CrewDays
// (common.hpp) keeps the total.
struct CrewConflictCost final : DayOverlapConstraint<CrewDays> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit CrewConflictCost(double weight = kDefaultWeight)
        : DayOverlapConstraint("crewConflictCost", weight, kDefaultLevel) {}
};

}  // namespace mnt

#endif  // MNT_SCORE_CONSTRAINT_CREW_CONFLICT_COST_HPP
