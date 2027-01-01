// Two toy domains small enough to brute-force, shared by the engine tests:
// - assignment shape: task assignment, a cost matrix and conflicting task pairs;
// - sequence shape: TSP, one or more cyclic routes over 2-D points.
// They also show how to write a SolutionTraits and an Objective.
#ifndef OPTIMARU_TESTS_ENGINE_FIXTURES_HPP
#define OPTIMARU_TESTS_ENGINE_FIXTURES_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/testing/check.hpp"

namespace engine_test {

using optimaru::Score;
using optimaru::testing::check;
using optimaru::testing::failures;

// Assignment shape. Each task goes to a worker. Hard: -1 per conflicting task pair on one worker.
// Soft: -cost[task][worker].
struct TaskAssignment {
    int workerCount = 0;
    std::vector<std::vector<long>> cost;         // [task][worker]
    std::vector<std::pair<int, int>> conflicts;  // task pairs
    std::vector<int> assignment;                 // decision variable; -1 = unassigned
};

// Sequence shape. Each route is a cycle over 2-D points. Soft: -its length.
struct TspSolution {
    std::vector<std::pair<double, double>> city;  // coordinates per element id
    std::vector<std::vector<int>> routes;         // the list decision variable
};

// A task assignment with pins. Each task costs its worker's index, so a pinned task on a high
// worker keeps the score from its best.
struct PinnedTasks {
    int workerCount = 0;
    std::vector<int> assignment;
    std::vector<char> pinned;
};

}  // namespace engine_test

template <>
struct optimaru::SolutionTraits<engine_test::TaskAssignment> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const engine_test::TaskAssignment& s) {
        return static_cast<int>(s.assignment.size());
    }
    static int value_count(const engine_test::TaskAssignment& s) { return s.workerCount; }
    static int value_of(const engine_test::TaskAssignment& s, int e) { return s.assignment[e]; }
    static void assign(engine_test::TaskAssignment& s, int e, int v) { s.assignment[e] = v; }
};

template <>
struct optimaru::SolutionTraits<engine_test::TspSolution> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;
    static int list_count(const engine_test::TspSolution& s) {
        return static_cast<int>(s.routes.size());
    }
    static int element_count(const engine_test::TspSolution& s) {
        return static_cast<int>(s.city.size());
    }
    static int list_size(const engine_test::TspSolution& s, int l) {
        return static_cast<int>(s.routes[l].size());
    }
    static int element_at(const engine_test::TspSolution& s, int l, int p) {
        return s.routes[l][p];
    }
    static void insert_element(engine_test::TspSolution& s, int l, int p, int e) {
        s.routes[l].insert(s.routes[l].begin() + p, e);
    }
    static int remove_element(engine_test::TspSolution& s, int l, int p) {
        int e = s.routes[l][p];
        s.routes[l].erase(s.routes[l].begin() + p);
        return e;
    }
    static void reverse_segment(engine_test::TspSolution& s, int l, int first, int last) {
        std::reverse(s.routes[l].begin() + first, s.routes[l].begin() + last + 1);
    }
};

template <>
struct optimaru::SolutionTraits<engine_test::PinnedTasks> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const engine_test::PinnedTasks& s) {
        return static_cast<int>(s.assignment.size());
    }
    static int value_count(const engine_test::PinnedTasks& s) { return s.workerCount; }
    static int value_of(const engine_test::PinnedTasks& s, int e) { return s.assignment[e]; }
    static void assign(engine_test::PinnedTasks& s, int e, int v) { s.assignment[e] = v; }
    static bool is_pinned(const engine_test::PinnedTasks& s, int e) { return s.pinned[e] != 0; }
};

namespace engine_test {

class TaskAssignmentCalculator : public optimaru::Objective<TaskAssignment> {
public:
    void rebuild(TaskAssignment& solution) override {
        sched_ = &solution;
        conflictsOf_.assign(solution.assignment.size(), {});
        for (auto [a, b] : solution.conflicts) {
            conflictsOf_[a].push_back(b);
            conflictsOf_[b].push_back(a);
        }
        costSum_ = 0;
        conflictCount_ = 0;
        for (int t = 0; t < static_cast<int>(solution.assignment.size()); ++t) {
            int w = solution.assignment[t];
            if (w < 0) continue;
            costSum_ += solution.cost[t][w];
            for (int u : conflictsOf_[t]) {
                if (u < t && solution.assignment[u] == w) ++conflictCount_;
            }
        }
    }

    void before_assign(int t) override { applyDelta(t, -1); }
    void after_assign(int t) override { applyDelta(t, +1); }

    Score score() override { return {-conflictCount_, -static_cast<double>(costSum_)}; }

protected:
    void applyDelta(int t, int sign) {
        int w = sched_->assignment[t];
        if (w < 0) return;
        costSum_ += sign * sched_->cost[t][w];
        for (int u : conflictsOf_[t]) {
            if (u != t && sched_->assignment[u] == w) conflictCount_ += sign;
        }
    }

    TaskAssignment* sched_ = nullptr;
    std::vector<std::vector<int>> conflictsOf_;
    long costSum_ = 0;
    std::int64_t conflictCount_ = 0;
};

// The 6-cycle of conflicts creates real local optima.
inline TaskAssignment buildTaskInstance() {
    TaskAssignment s;
    s.workerCount = 4;
    s.cost = {
            {7, 3, 9, 4}, {2, 8, 5, 6}, {6, 4, 3, 8}, {5, 9, 2, 7}, {8, 2, 6, 3}, {4, 6, 7, 2},
    };
    s.conflicts = {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {0, 5}};
    s.assignment.assign(6, -1);
    return s;
}

// No conflicts, so no local optima: every acceptor must reach the optimum, whatever its search
// power.
inline TaskAssignment buildSeparableInstance() {
    TaskAssignment s = buildTaskInstance();
    s.conflicts.clear();
    return s;
}

inline Score fullScore(const TaskAssignment& s) {
    long cost = 0;
    std::int64_t conflicts = 0;
    for (int t = 0; t < 6; ++t) cost += s.cost[t][s.assignment[t]];
    for (auto [a, b] : s.conflicts) {
        if (s.assignment[a] == s.assignment[b]) ++conflicts;
    }
    return {-conflicts, -static_cast<double>(cost)};
}

inline Score bruteForceOptimum(TaskAssignment s) {  // NOLINT: by-value scratch copy
    Score best{std::numeric_limits<std::int64_t>::min(), 0};
    for (int mask = 0; mask < 4096; ++mask) {  // 4^6 assignments
        int m = mask;
        for (int t = 0; t < 6; ++t) {
            s.assignment[t] = m % 4;
            m /= 4;
        }
        Score sc = fullScore(s);
        if (sc > best) best = sc;
    }
    return best;
}

inline double dist(const TspSolution& s, int a, int b) {
    double dx = s.city[a].first - s.city[b].first;
    double dy = s.city[a].second - s.city[b].second;
    return std::sqrt(dx * dx + dy * dy);
}

inline double routeLength(const TspSolution& s, const std::vector<int>& route) {
    if (route.size() < 2) return 0.0;
    double total = 0.0;
    for (std::size_t i = 0; i + 1 < route.size(); ++i) total += dist(s, route[i], route[i + 1]);
    total += dist(s, route.back(), route.front());  // close the cycle
    return total;
}

class TspCalculator final : public optimaru::Objective<TspSolution> {
public:
    void rebuild(TspSolution& solution) override {
        sched_ = &solution;
        length_.assign(solution.routes.size(), 0.0);
        total_ = 0.0;
        for (std::size_t l = 0; l < solution.routes.size(); ++l) {
            length_[l] = routeLength(solution, solution.routes[l]);
            total_ += length_[l];
        }
    }
    // Coarse-grained list hooks: re-derive the touched route's length (O(route)).
    void before_list_edit(int l) override { total_ -= length_[l]; }
    void after_list_edit(int l) override {
        length_[l] = routeLength(*sched_, sched_->routes[l]);
        total_ += length_[l];
    }
    Score score() override { return {0, -total_}; }

private:
    TspSolution* sched_ = nullptr;
    std::vector<double> length_;
    double total_ = 0.0;
};

inline TspSolution buildTsp(int routeCount) {
    TspSolution s;
    s.city = {{0, 0}, {10, 1}, {9, 8}, {2, 9}, {5, 5}, {12, 6}, {1, 4}, {7, 12}};
    s.routes.assign(routeCount, {});
    return s;
}

// Uniform-random cities with a fixed instance seed.
inline TspSolution buildRandomTsp(int routeCount, int cityCount) {
    TspSolution s;
    std::mt19937_64 g(99);
    std::uniform_real_distribution<double> u(0.0, 300.0);
    for (int i = 0; i < cityCount; ++i) {
        double x = u(g), y = u(g);
        s.city.emplace_back(x, y);
    }
    s.routes.assign(routeCount, {});
    return s;
}

}  // namespace engine_test

#endif  // OPTIMARU_TESTS_ENGINE_FIXTURES_HPP
