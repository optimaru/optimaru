#ifndef ALB_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define ALB_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "alb/model/domain.hpp"

namespace alb {

// The raw total of every default constraint, before weight, exponent and level. Integers; 0 = no
// violation.
struct RawCosts {
    std::int64_t stationCapacityCost = 0;
    std::int64_t taskPrecedenceCost = 0;
    std::int64_t maxStationsCost = 0;
    std::int64_t taskStationBoundsCost = 0;
    std::int64_t fixedTaskStationsCost = 0;
    std::int64_t forbiddenTaskStationsCost = 0;
    std::int64_t sameStationGroupsCost = 0;
    std::int64_t differentStationPairsCost = 0;
    std::int64_t usedStationsCost = 0;
    std::int64_t workloadImbalanceCost = 0;
};

// The full recompute: the final score of a default solve, and what the tests check the default
// assembly against. Unassigned tasks (station == -1) contribute nothing: an arc, pair or group
// member counts only while its tasks are assigned.
//
//   stationCapacityCost        per station, max(0, load - cycle time)
//   taskPrecedenceCost         arcs (b, a) with station(b) > station(a)
//   maxStationsCost            per task, max(0, station - max_stations + 1)
//   taskStationBoundsCost      per task, distance below min / above max station
//   fixedTaskStationsCost      per task, 1 when off its fixed station
//   forbiddenTaskStationsCost  per task, 1 when on a forbidden station
//   sameStationGroupsCost      per group, max(0, distinct stations - 1)
//   differentStationPairsCost  per pair, 1 when both share a station
//   usedStationsCost           stations with a load > 0
//   workloadImbalanceCost      max - min load over the used stations
class ScoreCalculator {
public:
    // The score at the default weights, also stored in problem.score. Prepares the problem if
    // needed.
    static Score score(AssemblyLineBalancingProblem& problem);

    // The raw total of every default constraint. Prepares the problem if needed.
    static RawCosts rawCosts(AssemblyLineBalancingProblem& problem);

    // Checks the problem, rebuilds the derived lookups and sets stationCount. Throws
    // std::invalid_argument on a cycle time or duration <= 0, max_stations < 1, a min_station or
    // fixed_station < 0, a max_station below min_station, a station < -1 or an index out of range.
    // Call it after editing the problem, never during a search.
    static void prepare(AssemblyLineBalancingProblem& problem);
};

}  // namespace alb

#endif  // ALB_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
