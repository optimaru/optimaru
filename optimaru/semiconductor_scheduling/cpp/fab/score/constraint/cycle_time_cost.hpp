#ifndef FAB_SCORE_CONSTRAINT_CYCLE_TIME_COST_HPP
#define FAB_SCORE_CONSTRAINT_CYCLE_TIME_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Time from a lot's release to its completion. Per lot with its last step assigned: max(0, last end
// - release time). The sum is the schedule's total_cycle_time.
struct CycleTimeCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr Term kTerm = Term::CycleTimeCost;

    explicit CycleTimeCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("cycleTimeCost", weight, kDefaultLevel, kTerm) {}

    static std::int64_t lotCost(const SemiconductorSchedule& schedule, int lot,
                                const ScorePlacement* const* route,
                                std::vector<std::int64_t>* items) {
        const Lot& l = schedule.lots[static_cast<std::size_t>(lot)];
        const ScorePlacement* last = route[l.operations.size() - 1];
        if (last == nullptr) return 0;
        return terms::emit(items, std::max<Time>(0, checked::sub(last->end, l.releaseTime)));
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_CYCLE_TIME_COST_HPP
