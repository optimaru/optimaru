#ifndef ALB_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define ALB_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include "alb/model/domain.hpp"

namespace alb {

// The checks and lookups of a problem, and the default score. Unassigned tasks (station == -1)
// contribute nothing: an arc, pair or group member counts only while its tasks are assigned.
class ScoreCalculator {
public:
    // The score of the default constraints, from nothing. Stored in problem.score too. Prepares the
    // problem if needed.
    static Score score(AssemblyLineBalancingProblem& problem);

    // Checks the problem, rebuilds the derived lookups and sets stationCount. Throws
    // std::invalid_argument on a cycle time or duration <= 0, max_stations < 1, a min_station or
    // fixed_station < 0, a max_station below min_station, a station < -1 or an index out of range.
    // Call it after editing the problem, never during a search.
    static void prepare(AssemblyLineBalancingProblem& problem);
};

}  // namespace alb

#endif  // ALB_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
