#ifndef FAB_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define FAB_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <vector>

#include "fab/model/domain.hpp"
#include "fab/score/calculation/score_terms.hpp"

namespace fab {

// What the constraints need: the checks and the lookups. And the raw costs and the default score of
// a schedule, each built from nothing.
class ScoreCalculator {
public:
    // Validates the schedule (std::invalid_argument) and fills its derived lookups. Does nothing on
    // a prepared one.
    static void prepare(SemiconductorSchedule& schedule);
    // prepare()'s checks of schedule.assignments, for a new list.
    static void validateAssignments(const SemiconductorSchedule& schedule,
                                    const std::vector<Assignment>& assignments);

    // Data mode: the raw costs of schedule.assignments.
    static RawTotals rawCosts(const SemiconductorSchedule& schedule, RawItems* items = nullptr);

    // The score of the default constraints: of schedule.assignments, or while searching, of the
    // current values.
    static Score defaultScore(SemiconductorSchedule& schedule);
    // Data mode: the default score of schedule.assignments. Stores score, makespan,
    // totalWeightedTardiness and totalCycleTime.
    static Score score(SemiconductorSchedule& schedule);

    // Data mode: stores makespan, totalWeightedTardiness and totalCycleTime.
    static void storeTotals(SemiconductorSchedule& schedule);
};

}  // namespace fab

#endif  // FAB_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
