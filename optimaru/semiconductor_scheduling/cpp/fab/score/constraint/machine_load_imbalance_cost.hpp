#ifndef FAB_SCORE_CONSTRAINT_MACHINE_LOAD_IMBALANCE_COST_HPP
#define FAB_SCORE_CONSTRAINT_MACHINE_LOAD_IMBALANCE_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Uneven load between the tools of an equipment group. Per group of at least two machines: max load
// - min load, a load being the summed length of a machine's assignments.
struct MachineLoadImbalanceCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr Term kTerm = Term::MachineLoadImbalanceCost;

    explicit MachineLoadImbalanceCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("machineLoadImbalanceCost", weight, kDefaultLevel, kTerm) {}

    static std::int64_t machineLoad(const PlacementList& rows) {
        std::int64_t load = 0;
        for (const ScorePlacement* p : rows)
            load = checked::add(load, checked::sub(p->end, p->start));
        return load;
    }
    // The loads of the group's machines, in machine order.
    static std::int64_t groupCost(const std::vector<std::int64_t>& loads,
                                  std::vector<std::int64_t>* items) {
        if (loads.size() < 2) return 0;
        const auto [low, high] = std::minmax_element(loads.begin(), loads.end());
        return terms::emit(items, checked::sub(*high, *low));
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_MACHINE_LOAD_IMBALANCE_COST_HPP
