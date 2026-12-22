#ifndef MNT_SCORE_CONSTRAINT_CREW_CONFLICT_COST_HPP
#define MNT_SCORE_CONSTRAINT_CREW_CONFLICT_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Hard, weight 1: crewConflictCost — the calendar days two jobs of the same
// crew overlap. Raw cost (one global total) = the summed pairwise overlap in
// days over every same-crew job pair, i.e. the sum over (crew, day) of
// C(jobs covering it, 2); 0 = no crew works two jobs on one day. CrewDays
// (common.hpp) keeps it.
//
// Global because the pairs span units: two jobs of one crew that start on
// different dates sit in different (start date, crew) cells.
struct CrewConflictCost final : DayOverlapConstraint<CrewDays> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit CrewConflictCost(double weight = kDefaultWeight)
        : DayOverlapConstraint("crewConflictCost", weight, kDefaultLevel) {}
};

}  // namespace mnt

#endif  // MNT_SCORE_CONSTRAINT_CREW_CONFLICT_COST_HPP
