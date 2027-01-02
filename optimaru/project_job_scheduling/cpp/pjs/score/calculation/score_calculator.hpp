#ifndef PJS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define PJS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "pjs/model/domain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace pjs {

// What the constraints need: the checked input and the lookups. And the dates of a schedule and its
// default score.
//
// The dates, in topological order:
//   predecessorsDoneDate = max(0, latest endDate of the predecessors)
//   startDate            = predecessorsDoneDate + delay
//   endDate              = startDate + duration of the execution mode
// An allocation is busy on the days [startDate, endDate). An unassigned one (modeDelay == -1) has
// delay and duration 0 and uses no resource.
class ScoreCalculator {
public:
    // The score of the default constraints, from nothing. Stored in schedule.score too, with the
    // derived dates updated.
    static Score score(ProjectJobSchedule& schedule);

    // The three levels as the calculator keeps them. Decoding the folded soft level would put a
    // soft total of 10^9 or more under medium.
    static Score levelsOf(const optimaru::DecomposedObjective<ProjectJobSchedule>& calculator);

    // The same as an engine score.
    static optimaru::Score calculateEngineScore(ProjectJobSchedule& schedule) {
        return toEngineScore(score(schedule));
    }

    // Checks the instance and computes maxModeCount, the successor lists and a topological order.
    // Throws std::invalid_argument on an index or value out of range, an id used twice, a job
    // without modes, a precedence cycle and resource use that could leave int. Does nothing on a
    // prepared schedule; score and Solver::solve call it.
    static void prepare(ProjectJobSchedule& schedule);

    // Writes the derived dates of every allocation. Requires prepare().
    static void updateDates(ProjectJobSchedule& schedule);
};

}  // namespace pjs

#endif  // PJS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
