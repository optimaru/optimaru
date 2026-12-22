#ifndef MNT_SCORE_CONSTRAINT_TAG_CONFLICT_COST_HPP
#define MNT_SCORE_CONSTRAINT_TAG_CONFLICT_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Soft, weight 1'000: tagConflictCost — the calendar days two jobs that
// share a tag overlap, counted once per SHARED tag. Raw cost (one global
// total) = the sum over (tag, day) of C(jobs covering it, 2), i.e. a pair
// sharing k tags and overlapping d days counts k * d; 0 = no two jobs with a
// common tag run on the same day. TagDays (common.hpp) keeps it.
//
// Global for the same reason as crewConflictCost: two jobs sharing a tag are
// generally in different (start date, crew) cells.
struct TagConflictCost final : DayOverlapConstraint<TagDays> {
    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit TagConflictCost(double weight = kDefaultWeight)
        : DayOverlapConstraint("tagConflictCost", weight, kDefaultLevel) {}
};

}  // namespace mnt

#endif  // MNT_SCORE_CONSTRAINT_TAG_CONFLICT_COST_HPP
