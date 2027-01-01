#ifndef ES_CONSTRUCT_CONSTRUCTION_HPP
#define ES_CONSTRUCT_CONSTRUCTION_HPP

#include "es/model/domain.hpp"
#include "es/solver.hpp"

namespace es {

// The start the Solver gives the engine: gives every unassigned shift an employee, day by day, the
// shifts with the fewest eligible employees first. Each goes to an eligible employee without a
// shift on that day, in this order: fewer than employee_run_repair_max_days days in a row so far,
// the day not undesired, the shortest run, the fewest skills, the fewest shifts. A shift stays open
// when there is none. Does nothing without guided_moves or employee_greedy_construction. The
// schedule must be prepared (ScoreCalculator::prepare).
void seedDayAwareInitialRoster(const Solver::Config& config, EmployeeSchedule& schedule);

}  // namespace es

#endif  // ES_CONSTRUCT_CONSTRUCTION_HPP
