#ifndef FAB_SCORE_CONSTRAINT_LOT_ROUTE_PRECEDENCE_COST_HPP
#define FAB_SCORE_CONSTRAINT_LOT_ROUTE_PRECEDENCE_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Route steps that start too early. Per lot: max(0, release time - start of the first step), plus
// max(0, previous end - start) for each consecutive pair of assigned steps.
struct LotRoutePrecedenceCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr Term kTerm = Term::LotRoutePrecedenceCost;

    explicit LotRoutePrecedenceCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("lotRoutePrecedenceCost", weight, kDefaultLevel, kTerm) {}

    // route[i] is the assignment of route step i (nullptr = none).
    static std::int64_t lotCost(const SemiconductorSchedule& schedule, int lot,
                                const ScorePlacement* const* route,
                                std::vector<std::int64_t>* items) {
        const Lot& l = schedule.lots[static_cast<std::size_t>(lot)];
        std::int64_t total = 0;
        if (route[0] != nullptr)
            total = checked::add(
                    total, terms::emit(items, std::max<Time>(0, checked::sub(l.releaseTime,
                                                                             route[0]->start))));
        for (std::size_t i = 1; i < l.operations.size(); ++i) {
            if (route[i - 1] == nullptr || route[i] == nullptr) continue;
            const Time early = checked::sub(route[i - 1]->end, route[i]->start);
            total = checked::add(total, terms::emit(items, std::max<Time>(0, early)));
        }
        return total;
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_LOT_ROUTE_PRECEDENCE_COST_HPP
