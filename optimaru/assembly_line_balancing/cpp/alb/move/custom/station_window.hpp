#ifndef ALB_MOVE_CUSTOM_STATION_WINDOW_HPP
#define ALB_MOVE_CUSTOM_STATION_WINDOW_HPP

#include <algorithm>

#include "alb/model/domain.hpp"

namespace alb {

// The stations a task may move to without breaking a precedence or its own limits: from its latest
// predecessor to its earliest successor, within [min_station, max_station] and below max_stations.
// Unassigned neighbours do not narrow it. Empty when lo > hi.
struct StationWindow {
    int lo;
    int hi;
};

inline StationWindow windowOf(const AssemblyLineBalancingProblem& problem, int task) {
    const Task& t = problem.tasks[task];
    int lo = std::max(0, t.minStation);
    int hi = problem.stationCount - 1;
    if (t.maxStation) hi = std::min(hi, *t.maxStation);
    if (problem.maxStations) hi = std::min(hi, *problem.maxStations - 1);
    for (int arc : problem.arcsIn[task]) {
        const int before = problem.tasks[problem.precedences[arc].before].station;
        if (before >= 0) lo = std::max(lo, before);
    }
    for (int arc : problem.arcsOut[task]) {
        const int after = problem.tasks[problem.precedences[arc].after].station;
        if (after >= 0) hi = std::min(hi, after);
    }
    return {lo, hi};
}

}  // namespace alb

#endif  // ALB_MOVE_CUSTOM_STATION_WINDOW_HPP
