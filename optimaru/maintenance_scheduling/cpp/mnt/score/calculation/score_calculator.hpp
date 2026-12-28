#ifndef MNT_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define MNT_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "mnt/model/domain.hpp"

namespace mnt {

// The full recompute at the default weights, which the default assembly is checked against (tests,
// ScoreChecks::Full). Days are calendar days of [startDate, endDate).
//
//   hard = -(crewConflictCost + minStartDateCost + maxEndDateCost)
//   soft = -(beforeIdealEndDateCost + 1'000'000 * afterIdealEndDateCost + 1'000 * tagConflictCost)
//
// The two conflict costs are counted per day: the sum over the days of C(jobs that day, 2) is the
// overlap of all pairs, because a job's days are contiguous. Unassigned jobs cost nothing, which
// the construction needs.
class ScoreCalculator {
public:
    static Score score(MaintenanceSchedule& schedule);

    // Checks the ids and the decision values (std::invalid_argument) and fills the derived fields:
    // tag ids, start dates, the end-date table and the day range. Does nothing on a prepared
    // schedule.
    static void prepare(MaintenanceSchedule& schedule);

    // C(n, 2).
    static std::int64_t pairs(std::int64_t n) { return n * (n - 1) / 2; }
};

}  // namespace mnt

#endif  // MNT_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
