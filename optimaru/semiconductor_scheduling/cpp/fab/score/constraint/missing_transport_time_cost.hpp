#ifndef FAB_SCORE_CONSTRAINT_MISSING_TRANSPORT_TIME_COST_HPP
#define FAB_SCORE_CONSTRAINT_MISSING_TRANSPORT_TIME_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Transport time missing between consecutive route steps. Per lot: max(0, transport time between
// the machine groups - (next start - previous end)) for each consecutive pair of assigned steps.
// The last transport_times entry wins; none = 0, which still charges a route overlap.
struct MissingTransportTimeCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr Term kTerm = Term::MissingTransportTimeCost;

    explicit MissingTransportTimeCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("missingTransportTimeCost", weight, kDefaultLevel, kTerm) {}

    static std::int64_t lotCost(const SemiconductorSchedule& schedule, int lot,
                                const ScorePlacement* const* route,
                                std::vector<std::int64_t>* items) {
        const Lot& l = schedule.lots[static_cast<std::size_t>(lot)];
        std::int64_t total = 0;
        for (std::size_t i = 1; i < l.operations.size(); ++i) {
            const ScorePlacement* previous = route[i - 1];
            const ScorePlacement* current = route[i];
            if (previous == nullptr || current == nullptr) continue;
            const Time wait = checked::sub(current->start, previous->end);
            const Time required = schedule.transportTime(
                    schedule.machines[static_cast<std::size_t>(previous->machine)].groupIndex,
                    schedule.machines[static_cast<std::size_t>(current->machine)].groupIndex);
            total = checked::add(
                    total, terms::emit(items, std::max<Time>(0, checked::sub(required, wait))));
        }
        return total;
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_MISSING_TRANSPORT_TIME_COST_HPP
