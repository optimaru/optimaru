#ifndef ALB_CONSTRUCTION_HPP
#define ALB_CONSTRUCTION_HPP

#include <vector>

#include "alb/model/domain.hpp"

namespace alb {

// The construction the Solver runs before the engine. The Python reference of the tests builds the
// same stations (tests/assembly_line_balancing/reference_assembly_line_balancing.py).

// The task indices in precedence order, level by level: a level holds the tasks whose predecessors
// are all in earlier ones, sorted by Task::id. Throws std::invalid_argument when the precedences
// have a cycle (a self-arc is one).
std::vector<int> topologicalOrder(const AssemblyLineBalancingProblem& problem);

// First fit along `order`, on a station pointer that only moves up: past a station the task would
// push beyond the cycle time, and to the station of an already assigned task, which keeps its
// place. At the end every other task with a fixed_station is moved there. Writes Task::station;
// does not prepare.
void constructStations(AssemblyLineBalancingProblem& problem, const std::vector<int>& order);

}  // namespace alb

#endif  // ALB_CONSTRUCTION_HPP
