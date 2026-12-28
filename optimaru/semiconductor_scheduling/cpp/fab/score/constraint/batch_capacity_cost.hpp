#ifndef FAB_SCORE_CONSTRAINT_BATCH_CAPACITY_COST_HPP
#define FAB_SCORE_CONSTRAINT_BATCH_CAPACITY_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Time a batch tool runs more lots than it holds. Per batch machine: the time-integrated excess of
// its assignments over the batch capacity.
struct BatchCapacityCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr Term kTerm = Term::BatchCapacityCost;

    explicit BatchCapacityCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("batchCapacityCost", weight, kDefaultLevel, kTerm) {}

    static std::int64_t machineCost(const SemiconductorSchedule& schedule, int machine,
                                    const PlacementList& rows, std::vector<std::int64_t>* items) {
        const Machine& m = schedule.machines[static_cast<std::size_t>(machine)];
        if (!m.isBatch()) return 0;
        return terms::emit(items, terms::overloadArea(rows, m.batchCapacity));
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_BATCH_CAPACITY_COST_HPP
