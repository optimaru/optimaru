#include "fp/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "fp/score/constraint/after_ideal_end_time_cost.hpp"
#include "fp/score/constraint/max_end_time_cost.hpp"
#include "fp/score/constraint/operator_cleaning_conflict_cost.hpp"
#include "fp/score/constraint/squared_makespan_cost.hpp"
#include "fp/score/constraint/unassigned_jobs_cost.hpp"
#include "optimaru/utils/unique_ids.hpp"

namespace fp {

namespace {

// The full recompute is the default assembly, so it reads the same
// constants the components carry. Integral, so every level is computed in
// int64, exactly. The medium weights are in
// medium units; toEngineScore folds the medium level (kMediumFold).
constexpr auto kMaxEndWeight = static_cast<std::int64_t>(MaxEndTimeCost::kDefaultWeight);
constexpr auto kCleaningConflictWeight =
        static_cast<std::int64_t>(OperatorCleaningConflictCost::kDefaultWeight);
constexpr auto kAfterIdealEndWeight =
        static_cast<std::int64_t>(AfterIdealEndTimeCost::kDefaultWeight);
constexpr auto kUnassignedWeight = static_cast<std::int64_t>(UnassignedJobsCost::kDefaultWeight);
constexpr auto kMakespanWeight = static_cast<std::int64_t>(SquaredMakespanCost::kDefaultWeight);
static_assert(kMaxEndWeight == MaxEndTimeCost::kDefaultWeight &&
                      kCleaningConflictWeight == OperatorCleaningConflictCost::kDefaultWeight &&
                      kAfterIdealEndWeight == AfterIdealEndTimeCost::kDefaultWeight &&
                      kUnassignedWeight == UnassignedJobsCost::kDefaultWeight &&
                      kMakespanWeight == SquaredMakespanCost::kDefaultWeight,
              "the full recompute assumes integral default weights");
static_assert(MaxEndTimeCost::kDefaultLevel == optimaru::Level::Hard &&
                      OperatorCleaningConflictCost::kDefaultLevel == optimaru::Level::Hard &&
                      AfterIdealEndTimeCost::kDefaultLevel == optimaru::Level::Medium &&
                      UnassignedJobsCost::kDefaultLevel == optimaru::Level::Medium &&
                      SquaredMakespanCost::kDefaultLevel == optimaru::Level::Soft,
              "the full recompute scores each term on its default "
              "level");

}  // namespace

void ScoreCalculator::throwMissingCleanup(const PackagingSchedule& s, int previousProduct,
                                          int product) {
    throw std::invalid_argument("Cleanup duration previousProduct (" +
                                s.products[previousProduct].name + ") to toProduct (" +
                                s.products[product].name + ") is missing.");
}

void ScoreCalculator::refresh(PackagingSchedule& schedule) {
    schedule.prepared = false;
    prepare(schedule);
}

void ScoreCalculator::requireCleanupForSearch(const PackagingSchedule& schedule) {
    if (schedule.lines.empty()) return;
    const std::size_t productCount = schedule.products.size();
    // Movable jobs per product: any two of them can become neighbours.
    std::vector<int> movable(productCount, 0);
    for (const Job& job : schedule.jobs) {
        if (!job.pinned) ++movable[static_cast<std::size_t>(job.productIndex)];
    }
    for (std::size_t p = 0; p < productCount; ++p) {
        if (movable[p] == 0) continue;
        for (std::size_t q = 0; q < productCount; ++q) {
            if (movable[q] == 0 || (p == q && movable[p] < 2)) continue;
            cleanupOrThrow(schedule, static_cast<int>(p), static_cast<int>(q));
        }
    }
    for (int l = 0; l < schedule.lineCount(); ++l) {
        const std::vector<int>& list = schedule.lines[l].jobs;
        const int prefix = schedule.pinnedPrefixLen[l];
        for (int i = 1; i < prefix; ++i) {
            cleanupOrThrow(schedule, schedule.jobs[list[i - 1]].productIndex,
                           schedule.jobs[list[i]].productIndex);
        }
        if (prefix == 0) continue;
        const int last = schedule.jobs[list[prefix - 1]].productIndex;
        for (std::size_t q = 0; q < productCount; ++q) {
            if (movable[q] != 0) cleanupOrThrow(schedule, last, static_cast<int>(q));
        }
    }
}

void ScoreCalculator::prepare(PackagingSchedule& schedule) {
    if (schedule.prepared) return;

    // Results are read by id, so every id names one thing.
    optimaru::require_unique_ids(schedule.products, "product");
    optimaru::require_unique_ids(schedule.operators, "operator");
    optimaru::require_unique_ids(schedule.lines, "line");
    optimaru::require_unique_ids(schedule.jobs, "job");

    const std::size_t productCount = schedule.products.size();
    if (schedule.cleanupMinutes.size() != productCount * productCount) {
        throw std::invalid_argument("cleanupMinutes must be a products x products matrix (" +
                                    std::to_string(productCount * productCount) + " entries, got " +
                                    std::to_string(schedule.cleanupMinutes.size()) + ")");
    }
    for (const Minutes cleanup : schedule.cleanupMinutes) {
        if (cleanup < 0 && cleanup != kMissingCleanup)
            throw std::invalid_argument("cleanup durations must be >= 0");
    }
    // Magnitudes: every time within +-kMaxTime and the longest chain any line
    // can hold (all durations plus a longest cleanup per job) within
    // kMaxChainMinutes, so no end time, lateness sum or squared makespan can
    // leave int64.
    Minutes longestCleanup = 0;
    for (const Minutes cleanup : schedule.cleanupMinutes) {
        if (cleanup > kMaxChainMinutes)
            throw std::invalid_argument("cleanup durations must be at most 2^31 minutes");
        longestCleanup = std::max(longestCleanup, cleanup);
    }
    auto requireTime = [](Minutes time, const std::string& what) {
        if (time < -kMaxTime || time > kMaxTime)
            throw std::invalid_argument(what + " must be within +-2^40 minutes");
    };
    Minutes chain = 0;
    for (const Job& job : schedule.jobs) {
        if (job.durationMinutes < 0)
            throw std::invalid_argument("job " + job.id + ": duration must be >= 0");
        if (job.productIndex < 0 || job.productIndex >= static_cast<int>(productCount))
            throw std::invalid_argument("job " + job.id + ": bad product index");
        requireTime(job.idealEndTime, "job " + job.id + ": ideal end time");
        requireTime(job.maxEndTime, "job " + job.id + ": max end time");
        if (job.durationMinutes > kMaxChainMinutes - chain ||
            longestCleanup > kMaxChainMinutes - chain - job.durationMinutes) {
            throw std::invalid_argument(
                    "the job durations and cleanup times add up to more than 2^31 minutes; "
                    "use coarser time units");
        }
        chain += job.durationMinutes + longestCleanup;
    }
    for (const Line& line : schedule.lines) {
        if (line.operator_index >= static_cast<int>(schedule.operators.size()))
            throw std::invalid_argument("line " + line.id + ": bad operator index");
        requireTime(line.startDateTime, "line " + line.id + ": start time");
    }

    // Every job may appear in at most one list (a line or the pool).
    const int jobCount = static_cast<int>(schedule.jobs.size());
    std::vector<char> seen(jobCount, 0);
    for (int l = 0; l < schedule.listCountWithPool(); ++l) {
        for (const int job : schedule.rawList(l)) {
            if (job < 0 || job >= jobCount)
                throw std::invalid_argument("job index out of range in list");
            if (seen[job])
                throw std::invalid_argument("job " + schedule.jobs[job].id +
                                            " appears in more than one list");
            seen[job] = 1;
        }
    }

    // A pinned job with no list stays unassigned: park it in the pool so the
    // construction heuristic cannot pick it up.
    for (int j = 0; j < jobCount; ++j) {
        if (schedule.jobs[j].pinned && !seen[j]) schedule.unassignedJobs.push_back(j);
    }
    // Pool order carries no meaning: normalize pinned jobs to the front so
    // the pool gets the same pinned-prefix shape as the lines.
    std::stable_partition(schedule.unassignedJobs.begin(), schedule.unassignedJobs.end(),
                          [&](int j) { return schedule.jobs[j].pinned; });

    // Pinned jobs must form a prefix of their line: the engine's list moves
    // insert/remove at arbitrary positions, so a pinned job after an
    // unpinned one could not keep its exact slot. (Pinning the jobs
    // already started always gives a prefix.)
    schedule.pinnedPrefixLen.assign(schedule.listCountWithPool(), 0);
    for (int l = 0; l < schedule.listCountWithPool(); ++l) {
        const std::vector<int>& list = schedule.rawList(l);
        std::size_t prefix = 0;
        while (prefix < list.size() && schedule.jobs[list[prefix]].pinned) ++prefix;
        for (std::size_t p = prefix; p < list.size(); ++p) {
            if (schedule.jobs[list[p]].pinned)
                throw std::invalid_argument("pinned job " + schedule.jobs[list[p]].id +
                                            " must be part of the pinned prefix of its line");
        }
        schedule.pinnedPrefixLen[l] = static_cast<int>(prefix);
    }

    schedule.engineToJob.clear();
    schedule.jobToEngine.assign(jobCount, -1);
    for (int j = 0; j < jobCount; ++j) {
        if (schedule.jobs[j].pinned) continue;
        schedule.jobToEngine[j] = static_cast<int>(schedule.engineToJob.size());
        schedule.engineToJob.push_back(j);
    }

    schedule.prepared = true;
}

void ScoreCalculator::updateShadowVariables(PackagingSchedule& schedule) {
    for (Job& job : schedule.jobs) {
        job.lineIndex = -1;
        job.startCleaningDateTime = kNoTime;
        job.startProductionDateTime = kNoTime;
        job.endDateTime = kNoTime;
    }
    for (int l = 0; l < schedule.lineCount(); ++l) {
        const Line& line = schedule.lines[l];
        int previousJob = -1;
        for (const int j : line.jobs) {
            Job& job = schedule.jobs[j];
            job.lineIndex = l;
            if (previousJob < 0) {
                // The first job starts cleaning AND production at the
                // line start (zero-length cleaning window).
                job.startCleaningDateTime = line.startDateTime;
                job.startProductionDateTime = line.startDateTime;
            } else {
                const Job& previous = schedule.jobs[previousJob];
                job.startCleaningDateTime = previous.endDateTime;
                job.startProductionDateTime =
                        job.startCleaningDateTime +
                        cleanupOrThrow(schedule, previous.productIndex, job.productIndex);
            }
            job.endDateTime = job.startProductionDateTime + job.durationMinutes;
            previousJob = j;
        }
    }
}

Score ConstraintBreakdown::toScore() const {
    return {-(kMaxEndWeight * maxEndTimeCost +
              kCleaningConflictWeight * operatorCleaningConflictCost),
            -(kAfterIdealEndWeight * afterIdealEndTimeCost +
              kUnassignedWeight * unassignedJobsCost),
            -(kMakespanWeight * squaredMakespanCost)};
}

ConstraintBreakdown ScoreCalculator::analyze(PackagingSchedule& schedule) {
    prepare(schedule);
    updateShadowVariables(schedule);
    ConstraintBreakdown breakdown;

    // maxEndTimeCost (hard) / afterIdealEndTimeCost (medium) /
    // unassignedJobsCost (medium).
    for (const Job& job : schedule.jobs) {
        if (job.endDateTime == kNoTime) {
            breakdown.unassignedJobsCost += job.durationMinutes;
            continue;
        }
        if (job.maxEndTime < job.endDateTime)
            breakdown.maxEndTimeCost += job.endDateTime - job.maxEndTime;
        if (job.idealEndTime < job.endDateTime)
            breakdown.afterIdealEndTimeCost += job.endDateTime - job.idealEndTime;
    }

    // operatorCleaningConflictCost (hard): every unique pair of assigned jobs
    // whose lines share an operator (lines with no operator count as
    // sharing one, too) and whose cleaning windows overlap. A deliberately
    // naive O(n^2) loop over the pairs.
    const int jobCount = static_cast<int>(schedule.jobs.size());
    for (int a = 0; a < jobCount; ++a) {
        const Job& jobA = schedule.jobs[a];
        if (jobA.lineIndex < 0) continue;
        for (int b = a + 1; b < jobCount; ++b) {
            const Job& jobB = schedule.jobs[b];
            if (jobB.lineIndex < 0) continue;
            if (schedule.lines[jobA.lineIndex].operator_index !=
                schedule.lines[jobB.lineIndex].operator_index)
                continue;
            const Minutes start = std::max(jobA.startCleaningDateTime, jobB.startCleaningDateTime);
            const Minutes end =
                    std::min(jobA.startProductionDateTime, jobB.startProductionDateTime);
            if (start < end) breakdown.operatorCleaningConflictCost += end - start;
        }
    }

    // squaredMakespanCost (soft): the last job of each non-empty line.
    for (const Line& line : schedule.lines) {
        if (line.jobs.empty()) continue;
        const Minutes makespan = schedule.jobs[line.jobs.back()].endDateTime - line.startDateTime;
        breakdown.squaredMakespanCost += makespan * makespan;
    }
    return breakdown;
}

Score ScoreCalculator::score(PackagingSchedule& schedule) {
    schedule.score = analyze(schedule).toScore();
    return schedule.score;
}

}  // namespace fp
