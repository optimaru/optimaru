#ifndef FAB_SCORE_CONSTRAINT_PINNED_ASSIGNMENTS_COST_HPP
#define FAB_SCORE_CONSTRAINT_PINNED_ASSIGNMENTS_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Frozen operations that moved. Per pin: 1 when its operation has no assignment or one on another
// machine, start or end (the batch id is ignored). The decoder keeps the pins, so only a seed or a
// given assignment list can break one.
struct PinnedAssignmentsCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr Term kTerm = Term::PinnedAssignmentsCost;

    explicit PinnedAssignmentsCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("pinnedAssignmentsCost", weight, kDefaultLevel, kTerm) {}

    // `pin` is an index into pinnedAssignments; `actual` is its operation's assignment (nullptr =
    // none).
    static std::int64_t pinCost(const SemiconductorSchedule& schedule, int pin,
                                const ScorePlacement* actual) {
        const Assignment& expected = schedule.pinnedAssignments[static_cast<std::size_t>(pin)];
        return actual == nullptr || actual->machine != expected.machine ||
                               actual->start != expected.start || actual->end != expected.end
                       ? 1
                       : 0;
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_PINNED_ASSIGNMENTS_COST_HPP
