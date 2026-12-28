#ifndef FAB_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define FAB_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <vector>

#include "fab/model/domain.hpp"
#include "fab/score/calculation/score_terms.hpp"

namespace fab {

// The full recompute at the default weights, which the tests check the default assembly against.
// The Python reference `constraint_costs` gives the same raw costs and per-item lists.
//
//   hard = -(sum of the 14 hard terms)
//   soft = -(preference + min batch size + load imbalance + 10 * weighted tardiness
//            + cycle time + makespan)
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
    // Search mode: the seed as given while it was complete and every row holds its seed value, else
    // decode(rows).
    static RawTotals searchStateRawCosts(const SemiconductorSchedule& schedule);

    // The default score of raw totals.
    static Score scoreOf(const RawTotals& raw);

    // Data mode: scores schedule.assignments and stores score, makespan, totalWeightedTardiness and
    // totalCycleTime.
    static Score score(SemiconductorSchedule& schedule);
    // Search mode: the score of the current values.
    static Score searchStateScore(const SemiconductorSchedule& schedule);

    // Stores makespan, totalWeightedTardiness and totalCycleTime.
    static void storeTotals(SemiconductorSchedule& schedule, const RawTotals& raw);
};

}  // namespace fab

#endif  // FAB_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
