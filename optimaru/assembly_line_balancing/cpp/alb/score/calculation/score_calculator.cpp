#include "alb/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "alb/constraints.hpp"
#include "optimaru/utils/unique_ids.hpp"

namespace alb {

namespace {

void requireIndex(int index, int count, const char* what) {
    if (index < 0 || index >= count) {
        throw std::invalid_argument(std::string(what) + " index " + std::to_string(index) +
                                    " is out of range 0.." + std::to_string(count - 1));
    }
}

}  // namespace

void ScoreCalculator::prepare(AssemblyLineBalancingProblem& problem) {
    // Results are read by id, so every id names one thing.
    optimaru::require_unique_ids(problem.tasks, "task");
    optimaru::require_unique_ids(problem.sameStationGroups, "same-station group");

    const int n = problem.taskCount();
    if (problem.cycleTime <= 0) throw std::invalid_argument("cycle_time must be positive");
    if (problem.maxStations && *problem.maxStations < 1)
        throw std::invalid_argument("max_stations must be >= 1");
    int top = -1;
    constexpr std::int64_t kMaxTotalDuration = std::int64_t{1} << 53;
    std::int64_t totalDuration = 0;
    for (const Task& task : problem.tasks) {
        if (task.duration <= 0)
            throw std::invalid_argument("task '" + task.id + "': duration must be positive");
        // The pydantic model checks these too; here for direct callers of the core, before the
        // construction copies a negative fixed station.
        if (task.minStation < 0)
            throw std::invalid_argument("task '" + task.id + "': min_station must be >= 0");
        if (task.maxStation && *task.maxStation < task.minStation) {
            throw std::invalid_argument("task '" + task.id +
                                        "': max_station must be >= min_station");
        }
        if (task.fixedStation && *task.fixedStation < 0)
            throw std::invalid_argument("task '" + task.id + "': fixed_station must be >= 0");
        if (task.station < -1) {
            throw std::invalid_argument("task '" + task.id + "': station " +
                                        std::to_string(task.station) + " is below -1");
        }
        if (task.fixedStation && *task.fixedStation >= problem.stationLimit()) {
            throw std::invalid_argument("task '" + task.id + "': fixed_station must be below " +
                                        std::to_string(problem.stationLimit()));
        }
        // At most 2^53, so that every load and score level stays exact in a double.
        if (task.duration > kMaxTotalDuration - totalDuration) {
            throw std::invalid_argument(
                    "the task durations add up to more than 2^53; use coarser time units");
        }
        totalDuration += task.duration;
        top = std::max(top, task.station);
    }
    problem.requireStationsInRange();

    problem.arcsOut.assign(n, {});
    problem.arcsIn.assign(n, {});
    for (std::size_t a = 0; a < problem.precedences.size(); ++a) {
        const Precedence& arc = problem.precedences[a];
        requireIndex(arc.before, n, "precedence task");
        requireIndex(arc.after, n, "precedence task");
        if (arc.before == arc.after) continue;  // a self-arc never costs anything
        problem.arcsOut[arc.before].push_back(static_cast<int>(a));
        problem.arcsIn[arc.after].push_back(static_cast<int>(a));
    }

    problem.groupMembers.assign(problem.sameStationGroups.size(), {});
    problem.groupsOf.assign(n, {});
    for (std::size_t g = 0; g < problem.sameStationGroups.size(); ++g) {
        std::vector<int>& members = problem.groupMembers[g];
        for (int task : problem.sameStationGroups[g].tasks) {
            requireIndex(task, n, "group task");
            if (std::find(members.begin(), members.end(), task) == members.end()) {
                members.push_back(task);
                problem.groupsOf[task].push_back(static_cast<int>(g));
            }
        }
    }

    problem.pairsOf.assign(n, {});
    for (std::size_t p = 0; p < problem.differentStationPairs.size(); ++p) {
        const TaskPair& pair = problem.differentStationPairs[p];
        requireIndex(pair.first, n, "pair task");
        requireIndex(pair.second, n, "pair task");
        problem.pairsOf[pair.first].push_back(static_cast<int>(p));
        if (pair.second != pair.first) problem.pairsOf[pair.second].push_back(static_cast<int>(p));
    }

    problem.forbiddenSorted.assign(n, {});
    for (int t = 0; t < n; ++t) {
        std::vector<int>& forbidden = problem.forbiddenSorted[t];
        forbidden = problem.tasks[t].forbiddenStations;
        std::sort(forbidden.begin(), forbidden.end());
        forbidden.erase(std::unique(forbidden.begin(), forbidden.end()), forbidden.end());
    }

    problem.stationCount = std::max(n, top + 1);
    problem.prepared = true;
}

Score ScoreCalculator::score(AssemblyLineBalancingProblem& problem) {
    if (!problem.prepared) prepare(problem);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(problem);
    problem.score = calculator.score();
    return problem.score;
}

}  // namespace alb
