#include "pjs/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "pjs/constraints.hpp"
#include "optimaru/utils/unique_ids.hpp"
#include "optimaru/utils/value_range.hpp"

namespace pjs {

void ScoreCalculator::prepare(ProjectJobSchedule& schedule) {
    if (schedule.prepared) return;

    // Results are read by id, so every id names one thing.
    optimaru::require_unique_ids(schedule.projects, "project");
    optimaru::require_unique_ids(schedule.resources, "resource");
    optimaru::require_unique_ids(schedule.jobs, "job");
    optimaru::require_unique_ids(schedule.allocations, "allocation");

    if (schedule.delayRangeSize < 1) {
        throw std::invalid_argument("delayRangeSize must be >= 1");
    }
    const int allocationCount = schedule.allocationCount();
    const int jobCount = static_cast<int>(schedule.jobs.size());
    const int projectCount = static_cast<int>(schedule.projects.size());
    const int resourceCount = static_cast<int>(schedule.resources.size());

    int maxModeCount = 1;
    for (int j = 0; j < jobCount; ++j) {
        const Job& job = schedule.jobs[j];
        if (job.project < 0 || job.project >= projectCount) {
            throw std::invalid_argument("job " + job.id + ": project index out of range");
        }
        if (job.executionModes.empty()) {
            throw std::invalid_argument("job " + job.id +
                                        ": every job needs at least one execution "
                                        "mode (SOURCE/SINK carry a "
                                        "zero-duration mode)");
        }
        maxModeCount = std::max(maxModeCount, static_cast<int>(job.executionModes.size()));
        for (const ExecutionMode& mode : job.executionModes) {
            for (const ResourceRequirement& req : mode.resourceRequirements) {
                if (req.resource < 0 || req.resource >= resourceCount) {
                    throw std::invalid_argument("execution mode " + mode.id +
                                                ": resource index out of range");
                }
            }
        }
    }
    schedule.maxModeCount = maxModeCount;
    optimaru::require_values_in_range(schedule.allocations, &Allocation::modeDelay,
                                      schedule.value_count(), "allocation", "mode_delay");

    // The successor lists, then Kahn's topological order.
    schedule.successorAllocations.assign(allocationCount, {});
    std::vector<int> indegree(allocationCount, 0);
    for (int a = 0; a < allocationCount; ++a) {
        const Allocation& allocation = schedule.allocations[a];
        if (allocation.job < 0 || allocation.job >= jobCount) {
            throw std::invalid_argument("allocation " + allocation.id + ": job index out of range");
        }
        for (int p : allocation.predecessorAllocations) {
            if (p < 0 || p >= allocationCount || p == a) {
                throw std::invalid_argument("allocation " + allocation.id +
                                            ": predecessor index out of range");
            }
            schedule.successorAllocations[p].push_back(a);
            ++indegree[a];
        }
    }
    // Resource use is summed in int. The most a schedule can ask of a resource, every allocation in
    // its hungriest mode, must fit together with the capacity.
    {
        constexpr std::int64_t kMaxUse = std::numeric_limits<int>::max();
        auto magnitude = [](int value) {
            return value < 0 ? -static_cast<std::int64_t>(value) : static_cast<std::int64_t>(value);
        };
        std::vector<std::vector<std::int64_t>> jobWorst(
                jobCount, std::vector<std::int64_t>(resourceCount, 0));
        std::vector<std::int64_t> modeUse(resourceCount, 0);
        for (int j = 0; j < jobCount; ++j) {
            for (const ExecutionMode& mode : schedule.jobs[j].executionModes) {
                std::fill(modeUse.begin(), modeUse.end(), 0);
                for (const ResourceRequirement& req : mode.resourceRequirements)
                    modeUse[req.resource] += magnitude(req.requirement);
                for (int r = 0; r < resourceCount; ++r)
                    jobWorst[j][r] = std::max(jobWorst[j][r], modeUse[r]);
            }
        }
        for (int r = 0; r < resourceCount; ++r) {
            std::int64_t worst = magnitude(schedule.resources[r].capacity);
            for (int a = 0; a < allocationCount && worst <= kMaxUse; ++a)
                worst += jobWorst[schedule.allocations[a].job][r];
            if (worst > kMaxUse) {
                throw std::invalid_argument(
                        "resource " + schedule.resources[r].id +
                        ": its capacity and the requirements of all jobs add up to more than "
                        "2^31 - 1; use coarser units");
            }
        }
    }

    schedule.topologicalOrder.clear();
    schedule.topologicalOrder.reserve(allocationCount);
    for (int a = 0; a < allocationCount; ++a) {
        if (indegree[a] == 0) schedule.topologicalOrder.push_back(a);
    }
    for (std::size_t head = 0; head < schedule.topologicalOrder.size(); ++head) {
        const int a = schedule.topologicalOrder[head];
        for (int s : schedule.successorAllocations[a]) {
            if (--indegree[s] == 0) schedule.topologicalOrder.push_back(s);
        }
    }
    if (static_cast<int>(schedule.topologicalOrder.size()) != allocationCount) {
        throw std::invalid_argument("the allocation precedence graph contains a cycle");
    }
    schedule.prepared = true;
}

void ScoreCalculator::updateDates(ProjectJobSchedule& schedule) {
    for (int a : schedule.topologicalOrder) {
        Allocation& allocation = schedule.allocations[a];
        int doneDate = 0;
        for (int p : allocation.predecessorAllocations) {
            doneDate = std::max(doneDate, schedule.allocations[p].endDate);
        }
        const int value = allocation.modeDelay;
        const int delay = value < 0 ? 0 : schedule.delayOfValue(value);
        const int duration = value < 0 ? 0 : schedule.executionModeOf(a, value).duration;
        allocation.predecessorsDoneDate = doneDate;
        allocation.startDate = doneDate + delay;
        allocation.endDate = allocation.startDate + duration;
    }
}

Score ScoreCalculator::levelsOf(
        const optimaru::DecomposedObjective<ProjectJobSchedule>& calculator) {
    const auto levels = calculator.level_scores();
    return {static_cast<std::int64_t>(levels.hard),
            optimaru::round_score_level(levels.medium, "medium"),
            optimaru::round_score_level(levels.soft, "soft")};
}

Score ScoreCalculator::score(ProjectJobSchedule& schedule) {
    prepare(schedule);
    updateDates(schedule);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(schedule);
    calculator.score();
    schedule.score = levelsOf(calculator);
    return schedule.score;
}

}  // namespace pjs
