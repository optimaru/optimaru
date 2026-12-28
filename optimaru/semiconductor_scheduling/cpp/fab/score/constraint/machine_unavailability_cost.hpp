#ifndef FAB_SCORE_CONSTRAINT_MACHINE_UNAVAILABILITY_COST_HPP
#define FAB_SCORE_CONSTRAINT_MACHINE_UNAVAILABILITY_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Processing time inside a machine's unavailable windows. Per machine: the overlap time, summed
// over its assignments and windows.
struct MachineUnavailabilityCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr Term kTerm = Term::MachineUnavailabilityCost;

    explicit MachineUnavailabilityCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("machineUnavailabilityCost", weight, kDefaultLevel, kTerm) {}

    static std::int64_t machineCost(const SemiconductorSchedule& schedule, int machine,
                                    const PlacementList& rows, std::vector<std::int64_t>* items) {
        const Machine& m = schedule.machines[static_cast<std::size_t>(machine)];
        std::int64_t total = 0;
        for (const ScorePlacement* p : rows) {
            for (const TimeWindow& window : m.unavailable)
                total = checked::add(
                        total, terms::emit(items, terms::overlap(p->start, p->end, window.start,
                                                                 window.end)));
        }
        return total;
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_MACHINE_UNAVAILABILITY_COST_HPP
