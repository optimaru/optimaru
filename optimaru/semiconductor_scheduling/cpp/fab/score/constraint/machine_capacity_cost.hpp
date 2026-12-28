#ifndef FAB_SCORE_CONSTRAINT_MACHINE_CAPACITY_COST_HPP
#define FAB_SCORE_CONSTRAINT_MACHINE_CAPACITY_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Overlapping processing time on a unary tool (batch capacity 1). Per machine: the time-integrated
// excess of its assignments over 1.
struct MachineCapacityCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr Term kTerm = Term::MachineCapacityCost;

    explicit MachineCapacityCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("machineCapacityCost", weight, kDefaultLevel, kTerm) {}

    // The machine's assignments in machine order. A batch tool adds no item (BatchCapacityCost has
    // it).
    static std::int64_t machineCost(const SemiconductorSchedule& schedule, int machine,
                                    const PlacementList& rows, std::vector<std::int64_t>* items) {
        if (schedule.machines[static_cast<std::size_t>(machine)].isBatch()) return 0;
        return terms::emit(items, terms::overloadArea(rows, 1));
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_MACHINE_CAPACITY_COST_HPP
