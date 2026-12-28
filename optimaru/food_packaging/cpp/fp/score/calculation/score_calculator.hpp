#ifndef FP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define FP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "fp/model/domain.hpp"

namespace fp {

// The raw total of every default constraint, before weight and level. Integers; 0 = no violation.
// Only for the C++ tests.
struct ConstraintBreakdown {
    std::int64_t maxEndTimeCost = 0;                // hard, minutes late
    std::int64_t operatorCleaningConflictCost = 0;  // hard, overlap minutes
    std::int64_t afterIdealEndTimeCost = 0;         // medium, minutes late
    std::int64_t unassignedJobsCost = 0;            // medium, unassigned minutes
    std::int64_t squaredMakespanCost = 0;           // soft, sum of makespan^2

    // The score at the default weights.
    Score toScore() const;
};

// The full recompute, which the tests check the default assembly against.
//
//   maxEndTimeCost                per job, minutes(end - maxEndTime) if positive
//   operatorCleaningConflictCost  per pair of jobs on lines that share an operator, the minutes
//                                 their cleaning windows [startCleaning, startProduction) overlap
//   afterIdealEndTimeCost         per job, minutes(end - idealEndTime) if positive
//   unassignedJobsCost            per unassigned job, its duration
//   squaredMakespanCost           per line, (end of the last job - line start)^2
class ScoreCalculator {
public:
    // Checks the instance and builds the engine view. Throws std::invalid_argument on duplicate
    // ids, a cleanup matrix of the wrong size, a negative duration or cleanup, a time or a sum
    // beyond the bounds of domain.hpp, an index out of range, a job in two lists and a pinned job
    // after an unpinned one. Pinned jobs in no list go to the unassigned pool. Does nothing on a
    // prepared schedule.
    static void prepare(PackagingSchedule& schedule);

    // prepare() again, for a caller that may have changed jobs, pins, lines, products or the
    // cleanup matrix since the last one.
    static void refresh(PackagingSchedule& schedule);

    // Throws std::invalid_argument when a search could put two jobs side by side whose products
    // have no cleanup entry: two movable jobs, the last pinned job of a line and a movable one, or
    // two neighbours of a pinned prefix. Requires prepare().
    static void requireCleanupForSearch(const PackagingSchedule& schedule);

    // The cleaning minutes of the pair; throws std::invalid_argument naming the two products when
    // it has no entry. Every score path reads the matrix through it. Inline, because the chain
    // walks call it per job.
    static Minutes cleanupOrThrow(const PackagingSchedule& schedule, int previousProduct,
                                  int product) {
        const Minutes cleanup = schedule.cleanup(previousProduct, product);
        if (cleanup == kMissingCleanup) throwMissingCleanup(schedule, previousProduct, product);
        return cleanup;
    }

private:
    [[noreturn]] static void throwMissingCleanup(const PackagingSchedule& schedule,
                                                 int previousProduct, int product);

public:
    // Writes every job's derived fields from the current lists. Throws std::invalid_argument when a
    // needed cleanup entry is missing.
    static void updateShadowVariables(PackagingSchedule& schedule);

    // The score at the default weights, also stored in schedule.score, with the derived fields
    // updated.
    static Score score(PackagingSchedule& schedule);

    // The same recompute as raw totals per constraint.
    static ConstraintBreakdown analyze(PackagingSchedule& schedule);
};

}  // namespace fp

#endif  // FP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
