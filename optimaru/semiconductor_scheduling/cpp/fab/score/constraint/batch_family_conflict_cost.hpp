#ifndef FAB_SCORE_CONSTRAINT_BATCH_FAMILY_CONFLICT_COST_HPP
#define FAB_SCORE_CONSTRAINT_BATCH_FAMILY_CONFLICT_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Different recipe families at the same time on a batch tool. Per batch machine: the overlap time
// of every pair of assignments of different families, comparing each, in machine order, with the
// later ones until one starts at or after its end.
struct BatchFamilyConflictCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr Term kTerm = Term::BatchFamilyConflictCost;

    explicit BatchFamilyConflictCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("batchFamilyConflictCost", weight, kDefaultLevel, kTerm) {}

    static std::int64_t machineCost(const SemiconductorSchedule& schedule, int machine,
                                    const PlacementList& rows, std::vector<std::int64_t>* items) {
        if (!schedule.machines[static_cast<std::size_t>(machine)].isBatch()) return 0;
        std::int64_t total = 0;
        for (std::size_t left = 0; left < rows.size(); ++left) {
            const ScorePlacement* a = rows[left];
            const int family = terms::familyOf(schedule, a);
            for (std::size_t right = left + 1; right < rows.size(); ++right) {
                const ScorePlacement* b = rows[right];
                if (b->start >= a->end) break;
                if (terms::familyOf(schedule, b) != family)
                    total = checked::add(
                            total,
                            terms::emit(items, terms::overlap(a->start, a->end, b->start, b->end)));
            }
        }
        return total;
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_BATCH_FAMILY_CONFLICT_COST_HPP
