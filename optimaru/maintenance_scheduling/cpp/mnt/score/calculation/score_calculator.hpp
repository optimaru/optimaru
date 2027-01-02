#ifndef MNT_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define MNT_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "mnt/model/domain.hpp"

namespace mnt {

// What the constraints need: the checks and the lookups. And the default score, for
// calculate_score, for the final score of a default solve and for the tests. Unassigned jobs cost
// nothing, which the construction needs.
class ScoreCalculator {
public:
    // The score of the default constraints, built from nothing. Also stores schedule.score.
    static Score score(MaintenanceSchedule& schedule);

    // Checks the ids and the decision values (std::invalid_argument) and fills the derived fields:
    // tag ids, start dates, the end-date table and the day range. Does nothing on a prepared
    // schedule.
    static void prepare(MaintenanceSchedule& schedule);
};

}  // namespace mnt

#endif  // MNT_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
