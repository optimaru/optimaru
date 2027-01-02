// The default score counted from nothing, without the components. A constraint that is on by
// default has its term here too.
#ifndef FP_TEST_REFERENCE_HPP
#define FP_TEST_REFERENCE_HPP

#include <algorithm>
#include <cstdint>

#include "fp/constraints.hpp"
#include "fp/model/domain.hpp"
#include "fp/score/calculation/score_calculator.hpp"

namespace fp::reference {

// The raw total of every default constraint, before weight and level.
struct Breakdown {
    std::int64_t maxEndTimeCost = 0;                // hard, minutes late
    std::int64_t operatorCleaningConflictCost = 0;  // hard, overlap minutes
    std::int64_t afterIdealEndTimeCost = 0;         // medium, minutes late
    std::int64_t unassignedJobsCost = 0;            // medium, unassigned minutes
    std::int64_t squaredMakespanCost = 0;           // soft, sum of makespan^2
};

// The components' default weights. They are integral, so the score is exact in int64.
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
              "the reference assumes integral default weights");
static_assert(MaxEndTimeCost::kDefaultLevel == optimaru::Level::Hard &&
                      OperatorCleaningConflictCost::kDefaultLevel == optimaru::Level::Hard &&
                      AfterIdealEndTimeCost::kDefaultLevel == optimaru::Level::Medium &&
                      UnassignedJobsCost::kDefaultLevel == optimaru::Level::Medium &&
                      SquaredMakespanCost::kDefaultLevel == optimaru::Level::Soft,
              "the reference scores each term on its default level");

inline Breakdown count(PackagingSchedule& schedule) {
    ScoreCalculator::prepare(schedule);
    ScoreCalculator::updateShadowVariables(schedule);
    Breakdown breakdown;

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

    // Every pair of assigned jobs whose lines share an operator (lines without one count as
    // sharing) and whose cleaning windows overlap. A plain O(n^2) loop.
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

    for (const Line& line : schedule.lines) {
        if (line.jobs.empty()) continue;
        const Minutes makespan = schedule.jobs[line.jobs.back()].endDateTime - line.startDateTime;
        breakdown.squaredMakespanCost += makespan * makespan;
    }
    return breakdown;
}

inline Score score(PackagingSchedule& schedule) {
    const Breakdown b = count(schedule);
    return {-(kMaxEndWeight * b.maxEndTimeCost +
              kCleaningConflictWeight * b.operatorCleaningConflictCost),
            -(kAfterIdealEndWeight * b.afterIdealEndTimeCost +
              kUnassignedWeight * b.unassignedJobsCost),
            -(kMakespanWeight * b.squaredMakespanCost)};
}

}  // namespace fp::reference

#endif  // FP_TEST_REFERENCE_HPP
