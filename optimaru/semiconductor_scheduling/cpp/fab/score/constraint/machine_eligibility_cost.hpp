#ifndef FAB_SCORE_CONSTRAINT_MACHINE_ELIGIBILITY_COST_HPP
#define FAB_SCORE_CONSTRAINT_MACHINE_ELIGIBILITY_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Operations that do not run on an eligible machine for its duration. Per operation: 1 without an
// assignment, on a machine that no option names, or with another length than that option's
// duration. Of a machine listed twice the last option counts.
struct MachineEligibilityCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr Term kTerm = Term::MachineEligibilityCost;

    explicit MachineEligibilityCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("machineEligibilityCost", weight, kDefaultLevel, kTerm) {}

    // `p` is the row's assignment (nullptr = none).
    static std::int64_t rowCost(const SemiconductorSchedule& schedule, int row,
                                const ScorePlacement* p) {
        if (p == nullptr) return 1;
        const MachineOption* option = schedule.operationOfRow(row).lastOptionOn(p->machine);
        return option == nullptr || checked::sub(p->end, p->start) != option->duration ? 1 : 0;
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_MACHINE_ELIGIBILITY_COST_HPP
