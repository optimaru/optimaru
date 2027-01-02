// An independent scorer for the C++ tests.
#ifndef PJS_TEST_REFERENCE_HPP
#define PJS_TEST_REFERENCE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "pjs/model/domain.hpp"
#include "pjs/score/calculation/score_calculator.hpp"
#include "pjs/score/constraint/makespan_cost.hpp"
#include "pjs/score/constraint/non_renewable_resource_capacity_cost.hpp"
#include "pjs/score/constraint/project_delay_cost.hpp"
#include "pjs/score/constraint/renewable_resource_capacity_cost.hpp"

namespace pjs::reference {

// Every default constraint, written out without a component's cost(): only the weights are theirs.
// The dates come from ScoreCalculator::updateDates, which the components do not use
// (ScheduleDates).

// The components' default weights. They are integral, so the score is exact in int64.
inline constexpr auto kNonRenewableWeight =
        static_cast<std::int64_t>(NonRenewableResourceCapacityCost::kDefaultWeight);
inline constexpr auto kRenewableWeight =
        static_cast<std::int64_t>(RenewableResourceCapacityCost::kDefaultWeight);
inline constexpr auto kProjectDelayWeight =
        static_cast<std::int64_t>(ProjectDelayCost::kDefaultWeight);
inline constexpr auto kMakespanWeight = static_cast<std::int64_t>(MakespanCost::kDefaultWeight);
static_assert(kNonRenewableWeight == NonRenewableResourceCapacityCost::kDefaultWeight &&
                      kRenewableWeight == RenewableResourceCapacityCost::kDefaultWeight &&
                      kProjectDelayWeight == ProjectDelayCost::kDefaultWeight &&
                      kMakespanWeight == MakespanCost::kDefaultWeight,
              "the reference assumes integral default weights");
static_assert(NonRenewableResourceCapacityCost::kDefaultLevel == optimaru::Level::Hard &&
                      RenewableResourceCapacityCost::kDefaultLevel == optimaru::Level::Hard &&
                      ProjectDelayCost::kDefaultLevel == optimaru::Level::Medium &&
                      MakespanCost::kDefaultLevel == optimaru::Level::Soft,
              "the reference scores each term on its default level");

// The score at the default weights, with the derived dates updated. An unassigned allocation uses
// no resource.
inline Score score(ProjectJobSchedule& schedule) {
    ScoreCalculator::prepare(schedule);
    ScoreCalculator::updateDates(schedule);

    const int resourceCount = static_cast<int>(schedule.resources.size());

    std::vector<std::int64_t> nonRenewableUsage(resourceCount, 0);
    std::vector<std::vector<int>> renewableUsage(resourceCount);

    for (int a = 0; a < schedule.allocationCount(); ++a) {
        const Allocation& allocation = schedule.allocations[a];
        if (allocation.modeDelay < 0) continue;  // unassigned: no resource usage
        const ExecutionMode& mode = schedule.executionModeOf(a, allocation.modeDelay);
        for (const ResourceRequirement& req : mode.resourceRequirements) {
            const Resource& resource = schedule.resources[req.resource];
            if (!resource.renewable) {
                nonRenewableUsage[req.resource] += req.requirement;
            } else if (allocation.endDate > allocation.startDate) {
                std::vector<int>& usage = renewableUsage[req.resource];
                if (static_cast<int>(usage.size()) < allocation.endDate)
                    usage.resize(allocation.endDate, 0);
                for (int d = allocation.startDate; d < allocation.endDate; ++d)
                    usage[d] += req.requirement;
            }
        }
    }

    std::int64_t nonRenewableExcess = 0;
    std::int64_t renewableExcess = 0;
    for (int r = 0; r < resourceCount; ++r) {
        const Resource& resource = schedule.resources[r];
        if (!resource.renewable) {
            if (nonRenewableUsage[r] > resource.capacity)
                nonRenewableExcess += nonRenewableUsage[r] - resource.capacity;
        } else {
            for (int used : renewableUsage[r]) {
                if (used > resource.capacity) renewableExcess += used - resource.capacity;
            }
        }
    }

    std::int64_t medium = 0;
    std::int64_t makespan = 0;
    bool hasSink = false;
    for (int a = 0; a < schedule.allocationCount(); ++a) {
        if (schedule.jobTypeOf(a) != JobType::SINK) continue;
        const int endDate = schedule.allocations[a].endDate;
        const int projectDelay = endDate - schedule.projectCriticalPathEndDateOf(a);
        if (projectDelay > 0) medium += projectDelay;
        makespan = hasSink ? std::max<std::int64_t>(makespan, endDate) : endDate;
        hasSink = true;
    }

    return Score{-(kNonRenewableWeight * nonRenewableExcess + kRenewableWeight * renewableExcess),
                 -(kProjectDelayWeight * medium), -(kMakespanWeight * makespan)};
}

}  // namespace pjs::reference

#endif  // PJS_TEST_REFERENCE_HPP
