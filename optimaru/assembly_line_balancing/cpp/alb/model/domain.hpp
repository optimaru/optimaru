#ifndef ALB_DOMAIN_HPP
#define ALB_DOMAIN_HPP

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace alb {

// The engine's own score, without a medium level. Every raw cost is an integer; soft is a double,
// exact for these magnitudes (< 2^53).
using Score = optimaru::Score;

// A task. `station` is the decision variable: a 0-based index, -1 = unassigned. Its range is
// AssemblyLineBalancingProblem::stationCount.
struct Task {
    std::string id;
    std::int64_t duration = 0;  // > 0 (checked by ScoreCalculator::prepare)
    int minStation = 0;
    std::optional<int> maxStation;    // none = no upper bound
    std::optional<int> fixedStation;  // none = not fixed (a penalty, not a pin)
    // As given, duplicates too; the scoring reads the sorted unique copy of prepare().
    std::vector<int> forbiddenStations;

    int station = -1;  // decision variable; -1 == unassigned

    bool isAssigned() const { return station >= 0; }
};

// `before` must not be on a later station than `after` (task indices). A duplicate arc counts once
// per copy. A self-arc costs nothing, but the construction refuses it as a cycle.
struct Precedence {
    int before = 0;
    int after = 0;
};

// Tasks that should share one station (indices; a task listed twice counts once).
struct TaskGroup {
    std::string id;
    std::vector<int> tasks;
};

// Two tasks that must not share a station. A pair of one task with itself costs 1 while the task is
// assigned.
struct TaskPair {
    int first = 0;
    int second = 0;
};

struct AssemblyLineBalancingProblem {
    std::int64_t cycleTime = 0;  // > 0: the capacity of every station
    std::vector<Task> tasks;
    std::vector<Precedence> precedences;
    std::optional<int> maxStations;  // none = no limit
    std::vector<TaskGroup> sameStationGroups;
    std::vector<TaskPair> differentStationPairs;

    // False: the Solver clears every station before its construction. True: the assigned stations
    // are the start. The Solver resets it to false after the solve.
    bool warmStart = false;

    // The engine draws stations from [0, stationCount): max(task count, 1 + max station), set by
    // ScoreCalculator::prepare(). It must not change during a search, because the calculator sizes
    // its per-station tables from it at every reset.
    int stationCount = 0;

    Score score;

    // Derived lookups, rebuilt by ScoreCalculator::prepare().
    bool prepared = false;
    std::vector<std::vector<int>> arcsOut;       // per task: arcs it is `before` of (no self-arcs)
    std::vector<std::vector<int>> arcsIn;        // per task: arcs it is `after` of (no self-arcs)
    std::vector<std::vector<int>> groupMembers;  // per group: distinct members, first-seen order
    std::vector<std::vector<int>> groupsOf;      // per task: the groups it belongs to (once each)
    std::vector<std::vector<int>> pairsOf;       // per task: its pairs (a self-pair once)
    std::vector<std::vector<int>> forbiddenSorted;  // per task: sorted, unique

    int taskCount() const { return static_cast<int>(tasks.size()); }

    // The highest station index a task may hold is one below the task count or below kMaxStations,
    // whichever is larger. The bound keeps a stray number from sizing the per-station tables.
    static constexpr int kMaxStations = 1 << 20;
    int stationLimit() const { return taskCount() > kMaxStations ? taskCount() : kMaxStations; }

    // Throws std::invalid_argument naming the task unless every Task::station is in
    // -1..stationLimit() - 1.
    void requireStationsInRange() const {
        const int limit = stationLimit();
        for (const Task& task : tasks) {
            if (task.station < -1 || task.station >= limit) {
                throw std::invalid_argument("task '" + task.id + "': station " +
                                            std::to_string(task.station) + " is outside -1.." +
                                            std::to_string(limit - 1));
            }
        }
    }

    // Processing time per station 0..max(station), empty stations as 0. Unassigned tasks do not
    // count.
    std::vector<std::int64_t> stationLoads() const {
        requireStationsInRange();
        int top = -1;
        for (const Task& task : tasks) top = task.station > top ? task.station : top;
        std::vector<std::int64_t> loads(static_cast<std::size_t>(top + 1), 0);
        for (const Task& task : tasks) {
            if (task.isAssigned()) loads[task.station] += task.duration;
        }
        return loads;
    }

    // Stations with a load > 0.
    int stationsUsed() const {
        int used = 0;
        for (std::int64_t load : stationLoads()) used += load > 0 ? 1 : 0;
        return used;
    }

    // The current station per task (-1 = unassigned).
    std::vector<int> assignment() const {
        std::vector<int> stations;
        stations.reserve(tasks.size());
        for (const Task& task : tasks) stations.push_back(task.station);
        return stations;
    }
};

}  // namespace alb

// Entities are tasks, the variable is Task::station, the values are the stations.
template <>
struct optimaru::SolutionTraits<alb::AssemblyLineBalancingProblem> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const alb::AssemblyLineBalancingProblem& problem) {
        return problem.taskCount();
    }
    static int value_count(const alb::AssemblyLineBalancingProblem& problem) {
        // Not a live max(station): the calculator sizes its tables from this at reset.
        if (!problem.prepared) {
            throw std::logic_error(
                    "alb: ScoreCalculator::prepare(problem) "
                    "must run before scoring or solving");
        }
        return problem.stationCount;
    }
    static int value_of(const alb::AssemblyLineBalancingProblem& problem, int taskIndex) {
        return problem.tasks[taskIndex].station;
    }
    static void assign(alb::AssemblyLineBalancingProblem& problem, int taskIndex, int station) {
        problem.tasks[taskIndex].station = station;
    }
};

#endif  // ALB_DOMAIN_HPP
