#ifndef FAB_SCORE_CONSTRAINT_MAKESPAN_COST_HPP
#define FAB_SCORE_CONSTRAINT_MAKESPAN_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// The latest end of the lots' last route steps (not of any assignment); 0 when no lot has its last
// step assigned. One value, which is the schedule's makespan.
struct MakespanCost final : ScheduleViewConstraint<MakespanCost, Per::Schedule> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MakespanCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("makespanCost", weight, kDefaultLevel) {}

    static std::int64_t scheduleCost(const SemiconductorSchedule& schedule,
                                     const ScorePlacement* const* placements,
                                     std::vector<std::int64_t>* items) {
        Time latest = 0;
        for (const Lot& l : schedule.lots) {
            const ScorePlacement* last =
                    placements[static_cast<std::size_t>(l.firstRow) + l.operations.size() - 1];
            if (last != nullptr) latest = std::max(latest, last->end);
        }
        return terms::emit(items, latest);
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_MAKESPAN_COST_HPP
