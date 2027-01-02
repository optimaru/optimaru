#ifndef FP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define FP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "fp/model/domain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace fp {

// The levels of the calculator's score before the medium fold, each rounded on its own. Decoding
// the folded soft level would put a soft total of 10^10 or more under medium.
Score levelScoreOf(const optimaru::DecomposedObjective<PackagingSchedule>& calculator);

// What the constraints need: the checks and the job times. And the default score.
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

    // The score of the default constraints, from nothing. Stored in schedule.score too. Updates the
    // derived fields.
    static Score score(PackagingSchedule& schedule);
};

}  // namespace fp

#endif  // FP_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
