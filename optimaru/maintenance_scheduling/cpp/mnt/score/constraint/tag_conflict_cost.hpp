#ifndef MNT_SCORE_CONSTRAINT_TAG_CONFLICT_COST_HPP
#define MNT_SCORE_CONSTRAINT_TAG_CONFLICT_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Calendar days two jobs that share a tag overlap, once per shared tag:
//
//   cost = sum over (tag, day) of C(jobs that day, 2)
//
// A pair with k common tags and d common days counts k * d. Global like crewConflictCost; TagDays
// (common.hpp) keeps the total.
struct TagConflictCost final : DayOverlapConstraint<TagDays> {
    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit TagConflictCost(double weight = kDefaultWeight)
        : DayOverlapConstraint("tagConflictCost", weight, kDefaultLevel) {}
};

}  // namespace mnt

#endif  // MNT_SCORE_CONSTRAINT_TAG_CONFLICT_COST_HPP
