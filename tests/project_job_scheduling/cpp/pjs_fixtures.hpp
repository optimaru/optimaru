// Instances and checks shared by the C++ tests.
#ifndef PJS_TEST_FIXTURES_HPP
#define PJS_TEST_FIXTURES_HPP

#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "pjs/model/domain.hpp"
#include "optimaru/testing/check.hpp"

namespace pjs_test {

using namespace pjs;

using optimaru::testing::check;
using optimaru::testing::failures;

inline void checkScore(const std::string& label, const Score& actual, long expectedHard,
                       long expectedMedium, long expectedSoft) {
    const bool ok = actual.hard == expectedHard && actual.medium == expectedMedium &&
                    actual.soft == expectedSoft;
    std::printf("  [%s] %-44s got=%s expected=%ldhard/%ldmedium/%ldsoft\n", ok ? "PASS" : "FAIL",
                label.c_str(), actual.str().c_str(), expectedHard, expectedMedium, expectedSoft);
    if (!ok) ++failures;
}

// One project, one resource; addJob below appends the jobs and allocations.
inline ProjectJobSchedule makeBase(int resourceCapacity, bool renewable, int criticalPathDuration) {
    ProjectJobSchedule schedule;
    schedule.projects.push_back({"1", 0, criticalPathDuration});
    schedule.resources.push_back({"1", resourceCapacity, renewable, 0});
    return schedule;
}

// Adds a job with one execution mode (and at most one requirement, on resource 0) and its
// allocation. Returns the allocation index.
inline int addJob(ProjectJobSchedule& schedule, JobType jobType, int duration,
                  int requirement,  // <= 0: no resource requirement
                  const std::vector<int>& predecessors,
                  int delay = -1)  // < 0: unassigned
{
    Job job;
    job.id = std::to_string(schedule.jobs.size());
    job.project = 0;
    job.jobType = jobType;
    ExecutionMode mode;
    mode.id = "m" + job.id;
    mode.duration = duration;
    if (requirement > 0) mode.resourceRequirements.push_back({0, requirement});
    job.executionModes.push_back(mode);
    schedule.jobs.push_back(job);

    Allocation allocation;
    allocation.id = job.id;
    allocation.job = static_cast<int>(schedule.jobs.size()) - 1;
    allocation.predecessorAllocations = predecessors;
    schedule.allocations.push_back(allocation);
    const int index = schedule.allocationCount() - 1;
    if (delay >= 0) {
        // Every job has one mode, so the value is the delay.
        schedule.allocations[index].modeDelay = delay;
    }
    return index;
}

// A random instance: `projectCount` projects of source + `standardPerProject` + sink, jobs with
// 1..3 execution modes, a random precedence graph, renewable and non-renewable resources.
inline ProjectJobSchedule buildRandomInstance(int projectCount, int standardPerProject,
                                              std::uint64_t seed, int delayRangeSize) {
    std::mt19937_64 rng(seed);
    ProjectJobSchedule schedule;
    schedule.delayRangeSize = delayRangeSize;

    schedule.resources.push_back({"global", 12, true, -1});
    for (int p = 0; p < projectCount; ++p) {
        schedule.projects.push_back({"P" + std::to_string(p), 2 * p, 10 + 3 * p});
        schedule.resources.push_back({"ren" + std::to_string(p), 10, true, p});
        schedule.resources.push_back({"non" + std::to_string(p), 30, false, p});
    }

    for (int p = 0; p < projectCount; ++p) {
        const int base = static_cast<int>(schedule.jobs.size());
        const int count = standardPerProject + 2;
        const std::vector<int> pool = {0, 1 + 2 * p, 2 + 2 * p};
        for (int i = 0; i < count; ++i) {
            Job job;
            job.id = "J" + std::to_string(base + i);
            job.project = p;
            job.jobType = i == 0           ? JobType::SOURCE
                          : i == count - 1 ? JobType::SINK
                                           : JobType::STANDARD;
            if (job.jobType == JobType::STANDARD) {
                const int modeCount = 1 + static_cast<int>(rng() % 3);
                for (int m = 0; m < modeCount; ++m) {
                    ExecutionMode mode;
                    mode.id = job.id + "m" + std::to_string(m);
                    mode.duration = 1 + static_cast<int>(rng() % 5);
                    const int reqCount = 1 + static_cast<int>(rng() % 2);
                    for (int r = 0; r < reqCount; ++r) {
                        mode.resourceRequirements.push_back(
                                {pool[rng() % pool.size()], 1 + static_cast<int>(rng() % 5)});
                    }
                    job.executionModes.push_back(mode);
                }
            } else {
                job.executionModes.push_back({job.id + "m0", 0, {}});
            }
            schedule.jobs.push_back(job);

            Allocation allocation;
            allocation.id = job.id;
            allocation.job = base + i;
            if (job.jobType != JobType::STANDARD)
                allocation.modeDelay = 0;  // preassigned (mode 0, delay 0)
            schedule.allocations.push_back(allocation);
        }
        // Edges only go forward: the source feeds the first jobs, every STANDARD job 1 or 2 later
        // ones, the last one the sink.
        for (int i = 1; i < count - 1; ++i) {
            schedule.allocations[base + i].predecessorAllocations.push_back(i <= 2 ? base
                                                                                   : base + i - 1);
            if (i >= 3 && rng() % 2 == 0) {
                schedule.allocations[base + i].predecessorAllocations.push_back(
                        base + 1 + static_cast<int>(rng() % (i - 1)));
            }
        }
        schedule.allocations[base + count - 1].predecessorAllocations.push_back(base + count - 2);
    }
    return schedule;
}

}  // namespace pjs_test

#endif  // PJS_TEST_FIXTURES_HPP
