// optimaru::DisruptionCost, the distance from a reference plan:
//   (a) the count by hand, on both shapes, the predecessor term included
//   (b) assignment shape: a solve under ScoreChecks::Full (the O(1) deltas
//       checked against a full recompute), and a heavy weight keeps the
//       reference
//   (c) sequence shape: every preview against the applied score, with and
//       without the predecessor term; a solve under ScoreChecks::Full; a
//       heavy weight keeps the reference
//   (d) the reference must fit the problem
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <stdexcept>
#include <vector>

#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/score/constraint/disruption_cost.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/testing/check.hpp"
#include "optimaru/testing/preview_parity.hpp"

namespace {

using optimaru::DisruptionCost;
using optimaru::DisruptionReference;
using optimaru::testing::check;
using optimaru::testing::failures;

// Tasks on workers; each task costs cost[task][worker].
struct Tasks {
    int workers = 0;
    std::vector<std::vector<double>> cost;  // [task][worker]
    std::vector<int> worker;                // -1 = unassigned
};

// Cities on routes (open paths from the origin).
struct Routes {
    std::vector<std::pair<double, double>> city;
    std::vector<std::vector<int>> routes;
};

// Routes whose last list is an unassigned pool, as vehicle routing's.
struct PooledRoutes : Routes {};

}  // namespace

template <>
struct optimaru::SolutionTraits<Tasks> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const Tasks& s) { return static_cast<int>(s.worker.size()); }
    static int value_count(const Tasks& s) { return s.workers; }
    static int value_of(const Tasks& s, int e) { return s.worker[static_cast<std::size_t>(e)]; }
    static void assign(Tasks& s, int e, int v) { s.worker[static_cast<std::size_t>(e)] = v; }
};

template <>
struct optimaru::SolutionTraits<Routes> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;
    static int list_count(const Routes& s) { return static_cast<int>(s.routes.size()); }
    static int element_count(const Routes& s) { return static_cast<int>(s.city.size()); }
    static int list_size(const Routes& s, int l) {
        return static_cast<int>(s.routes[static_cast<std::size_t>(l)].size());
    }
    static int element_at(const Routes& s, int l, int p) {
        return s.routes[static_cast<std::size_t>(l)][static_cast<std::size_t>(p)];
    }
    static void insert_element(Routes& s, int l, int p, int e) {
        auto& route = s.routes[static_cast<std::size_t>(l)];
        route.insert(route.begin() + p, e);
    }
    static int remove_element(Routes& s, int l, int p) {
        auto& route = s.routes[static_cast<std::size_t>(l)];
        const int e = route[static_cast<std::size_t>(p)];
        route.erase(route.begin() + p);
        return e;
    }
    static void reverse_segment(Routes& s, int l, int first, int last) {
        auto& route = s.routes[static_cast<std::size_t>(l)];
        std::reverse(route.begin() + first, route.begin() + last + 1);
    }
};

template <>
struct optimaru::SolutionTraits<PooledRoutes> : optimaru::SolutionTraits<Routes> {
    static int unassigned_list(const PooledRoutes& s) {
        return static_cast<int>(s.routes.size()) - 1;
    }
};

namespace {

struct TaskCost final : optimaru::UnitConstraint<Tasks> {
    TaskCost() : UnitConstraint("taskCost", 1.0, optimaru::Level::Soft) {}
    double cost(const Tasks& s, int unit, const std::vector<int>& members) const override {
        double total = 0.0;
        for (int task : members)
            total += s.cost[static_cast<std::size_t>(task)][static_cast<std::size_t>(unit)];
        return total;
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const Tasks& s, int unit, const std::vector<int>&, int task) const override {
        return s.cost[static_cast<std::size_t>(task)][static_cast<std::size_t>(unit)];
    }
};

double distance(const Routes& s, int a, int b) {
    const auto& p = s.city[static_cast<std::size_t>(a)];
    const auto& q = s.city[static_cast<std::size_t>(b)];
    return std::hypot(p.first - q.first, p.second - q.second);
}

// The length of an open route from the origin (city 0 is a city like any other).
struct RouteLength final : optimaru::UnitConstraint<Routes> {
    RouteLength() : UnitConstraint("routeLength", 1.0, optimaru::Level::Soft) {}
    double cost(const Routes& s, int, const std::vector<int>& members) const override {
        double total = 0.0;
        for (std::size_t i = 0; i < members.size(); ++i) {
            const auto& p = s.city[static_cast<std::size_t>(members[i])];
            total += i == 0 ? std::hypot(p.first, p.second)
                            : distance(s, members[i - 1], members[i]);
        }
        return total;
    }
};

Tasks randomTasks(int tasks, int workers, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> unit(0.0, 10.0);
    Tasks s;
    s.workers = workers;
    s.cost.assign(static_cast<std::size_t>(tasks),
                  std::vector<double>(static_cast<std::size_t>(workers)));
    for (auto& row : s.cost)
        for (double& c : row) c = std::round(unit(rng));
    s.worker.assign(static_cast<std::size_t>(tasks), -1);
    return s;
}

Routes randomRoutes(int cities, int routes, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> coordinate(0.0, 100.0);
    Routes s;
    for (int c = 0; c < cities; ++c) s.city.emplace_back(coordinate(rng), coordinate(rng));
    s.routes.assign(static_cast<std::size_t>(routes), {});
    return s;
}

// Every element on its reference list, from scratch.
int movedFromScratch(const DisruptionReference& reference, const Routes& s) {
    int moved = 0;
    for (std::size_t e = 0; e < reference.unit_of.size(); ++e) {
        if (reference.unit_of[e] < 0) continue;
        bool kept = false;
        for (int element : s.routes[static_cast<std::size_t>(reference.unit_of[e])])
            kept = kept || element == static_cast<int>(e);
        moved += kept ? 0 : 1;
    }
    return moved;
}

void verifyByHand() {
    std::printf("== (a) The count by hand ==\n");
    {
        // Reference: tasks 0 1 on worker 0, task 2 on worker 1, task 3 unassigned.
        DisruptionCost<Tasks> cost(DisruptionReference::of_values({0, 0, 1, -1}));
        Tasks s;
        s.workers = 2;
        s.worker = {0, 1, 1, 0};
        cost.on_reset(s);
        // Worker 0 kept task 0 and lost task 1; worker 1 lost nothing; task 3 had nothing to keep.
        check(cost.cost(s, 0, {0, 3}) == 1.0 && cost.cost(s, 1, {1, 2}) == 0.0,
              "assignment: one task moved costs 1, at the worker it left");
        check(cost.delta_cost(s, 0, {3}, 0) == -1.0 && cost.delta_cost(s, 0, {3}, 1) == -1.0 &&
                      cost.delta_cost(s, 1, {2}, 1) == 0.0,
              "assignment: a task joining its reference worker takes 1 off");
        check(cost.cost(s, 0, {}) == 2.0, "assignment: an empty worker has lost its two tasks");
    }
    {
        // Reference: route 0 = 0 1 2, route 1 = 3 4; city 5 in no route.
        const DisruptionReference reference = DisruptionReference::of_lists({{0, 1, 2}, {3, 4}}, 6);
        Routes s = randomRoutes(6, 2, 1);
        DisruptionCost<Routes> lists(reference);
        DisruptionCost<Routes> orders(reference, 0.5);
        lists.on_reset(s);
        orders.on_reset(s);
        check(lists.cost(s, 0, {0, 1, 2}) == 0.0 && orders.cost(s, 0, {0, 1, 2}) == 0.0,
              "sequence: the reference itself costs nothing");
        check(lists.cost(s, 0, {2, 1, 0}) == 0.0 && orders.cost(s, 0, {2, 1, 0}) == 1.5,
              "sequence: a reversed route keeps its elements; three changed predecessors cost 1.5");
        // 2 left route 0 for route 1, behind 4: route 0 lost one; 2's predecessor changed.
        check(lists.cost(s, 0, {0, 1}) == 1.0 && lists.cost(s, 1, {3, 4, 2}) == 0.0,
              "sequence: an element on another list costs 1, at the list it left");
        check(orders.cost(s, 0, {0, 1}) == 1.0 && orders.cost(s, 1, {3, 4, 2}) == 0.5,
              "sequence: ... plus the predecessor term where it now is");
        check(orders.cost(s, 1, {5, 3, 4}) == 0.5,
              "sequence: an element without a reference never counts; the one after it does");
        check(orders.cost(s, 1, {3, 1, 4}) == 0.5 + 0.5 && lists.cost(s, 1, {3, 1, 4}) == 0.0,
              "sequence: an element joining a list costs nothing there but the predecessors it "
              "changes: its own and the next one's");
    }
    std::printf("\n");
}

// Bed allocation's way to leave an entity out: a value of its own, the last one.
struct Beds {
    int beds = 0;
    std::vector<int> bed;
};

}  // namespace

template <>
struct optimaru::SolutionTraits<Beds> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const Beds& s) { return static_cast<int>(s.bed.size()); }
    static int value_count(const Beds& s) { return s.beds + 1; }
    static int unassigned_value(const Beds& s) { return s.beds; }
    static int value_of(const Beds& s, int e) { return s.bed[static_cast<std::size_t>(e)]; }
    static void assign(Beds& s, int e, int value) { s.bed[static_cast<std::size_t>(e)] = value; }
};

namespace {

void verifyUnassignedValue() {
    std::printf("== An unassigned value in the reference ==\n");
    const Beds earlier{2, {0, 2, 1, -1}};  // entity 1 without a bed, entity 3 not decided
    const Beds now{2, {2, 0, 1, 1}};
    for (const bool plain : {false, true}) {
        DisruptionCost<Beds> cost(plain ? DisruptionReference::of_values(earlier.bed)
                                        : DisruptionReference::of(earlier));
        cost.on_reset(now);
        check(cost.cost(now, 0, {1}) == 1.0 && cost.cost(now, 1, {2, 3}) == 0.0,
              "an entity that lost its bed costs 1, at the bed it left");
        check(cost.cost(now, 2, {0}) == 0.0 && cost.delta_cost(now, 2, {}, 1) == 0.0,
              "an entity the reference leaves without a bed had nothing to keep");
    }
    bool refused = false;
    try {
        DisruptionCost<Beds> cost(DisruptionReference::of(Beds{3, {2, 0, 1, 3}}));
        cost.on_reset(now);
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    check(refused, "a bed of a larger problem is not taken for this one's unassigned value");
    std::printf("\n");
}

void verifyAssignment() {
    std::printf("== (b) Assignment shape ==\n");
    Tasks base = randomTasks(40, 6, 11);
    // The reference: a plan solved without the constraint.
    Tasks reference = base;
    {
        optimaru::Settings config;
        config.stop.step_limit = 4000;
        config.run.seed = 1;
        optimaru::DecomposedObjective<Tasks> objective;
        objective.emplace<TaskCost>();
        optimaru::Solver<Tasks>(config).solve(reference, objective);
    }
    // The costs change; solve again, from scratch, with the reference weighed in.
    auto changed = base;
    std::mt19937_64 rng(5);
    for (auto& row : changed.cost)
        for (double& c : row)
            c = std::max(0.0, c + static_cast<double>(static_cast<int>(rng() % 7) - 3));
    auto solveWith = [&](double weight, optimaru::ScoreChecks checks) {
        Tasks s = changed;
        optimaru::Settings config;
        config.stop.step_limit = 6000;
        config.run.seed = 3;
        config.run.score_checks = checks;
        optimaru::DecomposedObjective<Tasks> objective;
        objective.emplace<TaskCost>();
        auto disruption =
                std::make_unique<DisruptionCost<Tasks>>(DisruptionReference::of(reference));
        disruption->set_weight(weight);
        objective.add(std::move(disruption));
        optimaru::Solver<Tasks>(config).solve(s, objective);
        int moved = 0;
        for (std::size_t t = 0; t < s.worker.size(); ++t)
            moved += s.worker[t] != reference.worker[t];
        return moved;
    };
    bool threw = false;
    try {
        solveWith(1.0, optimaru::ScoreChecks::Full);
    } catch (const optimaru::ScoreMismatchError&) {
        threw = true;
    }
    check(!threw, "a solve with the disruption cost passes ScoreChecks::Full");
    const int free = solveWith(0.0, optimaru::ScoreChecks::Off);
    const int light = solveWith(1.0, optimaru::ScoreChecks::Off);
    const int heavy = solveWith(1000.0, optimaru::ScoreChecks::Off);
    std::printf("    tasks moved: %d at weight 0, %d at weight 1, %d at weight 1000\n", free, light,
                heavy);
    check(heavy == 0, "a heavy weight keeps the reference");
    check(light <= free && free > 0, "a light weight moves no more tasks than none");
    std::printf("\n");
}

void verifySequence() {
    std::printf("== (c) Sequence shape ==\n");
    Routes s = randomRoutes(30, 4, 17);
    for (int c = 0; c < 30; ++c) s.routes[static_cast<std::size_t>(c % 4)].push_back(c);
    // A reference that differs: every fifth city elsewhere, two cities in no route.
    std::vector<std::vector<int>> lists(4);
    for (int c = 0; c < 28; ++c)
        lists[static_cast<std::size_t>((c % 5 == 0 ? c + 1 : c) % 4)].push_back(c);
    const DisruptionReference reference = DisruptionReference::of_lists(lists, 30);
    for (double predecessor : {0.0, 0.25}) {
        optimaru::DecomposedObjective<Routes> objective;
        objective.emplace<RouteLength>();
        objective.add(std::make_unique<DisruptionCost<Routes>>(reference, predecessor));
        Routes working = s;
        optimaru::Editor<Routes> editor(working, objective);
        const optimaru::testing::PreviewParity parity =
                optimaru::testing::run_preview_parity(editor, objective, /*seed=*/23, 3000);
        check(parity.all_equal() && parity.declined == 0 && parity.previewed > 1500,
              predecessor == 0.0 ? "every preview equals the applied score (lists only)"
                                 : "every preview equals the applied score (with predecessors)");
    }
    auto solveWith = [&](double weight, double predecessor, optimaru::ScoreChecks checks) {
        Routes working = randomRoutes(30, 4, 17);
        optimaru::Settings config;
        config.stop.step_limit = 5000;
        config.run.seed = 7;
        config.run.score_checks = checks;
        optimaru::DecomposedObjective<Routes> objective;
        objective.emplace<RouteLength>();
        auto disruption = std::make_unique<DisruptionCost<Routes>>(reference, predecessor);
        disruption->set_weight(weight);
        objective.add(std::move(disruption));
        optimaru::Solver<Routes>(config).solve(working, objective);
        return working;
    };
    bool threw = false;
    try {
        solveWith(10.0, 0.3, optimaru::ScoreChecks::Full);
    } catch (const optimaru::ScoreMismatchError&) {
        threw = true;
    }
    check(!threw,
          "a solve with the disruption cost and its predecessor term passes ScoreChecks::Full");
    const Routes free = solveWith(0.0, 0.0, optimaru::ScoreChecks::Off);
    const Routes heavy = solveWith(1000.0, 0.0, optimaru::ScoreChecks::Off);
    std::printf("    cities off their reference route: %d at weight 0, %d at weight 1000\n",
                movedFromScratch(reference, free), movedFromScratch(reference, heavy));
    check(movedFromScratch(reference, heavy) == 0 && movedFromScratch(reference, free) > 0,
          "a heavy weight keeps every city on its reference route");
    const Routes ordered = solveWith(1000.0, 1.0, optimaru::ScoreChecks::Off);
    bool same = true;
    for (std::size_t l = 0; l < lists.size(); ++l) {
        std::vector<int> kept;
        for (int c : ordered.routes[l])
            if (c < 28) kept.push_back(c);
        same = same && kept == lists[l];
    }
    check(same, "with the predecessor term as heavy, the reference order is kept too");
    std::printf("\n");
}

void verifyMismatch() {
    std::printf("== (d) The reference must fit the problem ==\n");
    Tasks s = randomTasks(5, 2, 3);
    DisruptionCost<Tasks> tooShort(DisruptionReference::of_values({0, 1}));
    tooShort.on_reset(s);
    // Tasks 2.. are past the end of the reference: new, so they never count.
    int shortCost = 0;
    for (int w = 0; w < 2; ++w) {
        std::vector<int> members;
        for (int e = 0; e < 5; ++e)
            if (s.worker[static_cast<std::size_t>(e)] == w) members.push_back(e);
        shortCost += static_cast<int>(tooShort.cost(s, w, members));
    }
    check(shortCost == (s.worker[0] != 0 ? 1 : 0) + (s.worker[1] != 1 ? 1 : 0),
          "a reference shorter than the problem leaves the rest without a reference");
    DisruptionCost<Tasks> tooLong(DisruptionReference::of_values({0, 1, 0, 1, 0, 1}));
    bool threw = false;
    try {
        tooLong.on_reset(s);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    check(threw, "a reference longer than the problem is refused at reset");
    DisruptionCost<Tasks> outside(DisruptionReference::of_values({0, 1, 2, 0, 0}));
    threw = false;
    try {
        outside.on_reset(s);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    check(threw, "a reference value the problem does not have is refused");
    threw = false;
    try {
        DisruptionCost<Tasks> ordered(DisruptionReference::of_values({0}), 0.5);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    check(threw, "a predecessor weight on the assignment shape is refused");
    threw = false;
    try {
        DisruptionReference::of_lists({{0, 1}, {1}}, 3);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    check(threw, "an element in two reference lists is refused");
    {
        // Read off a plan with a pool: route 0 = 0 1, the pool = 2. City 2 had
        // nothing to keep, so routing it later costs nothing.
        PooledRoutes pooled;
        pooled.city.assign(3, {0.0, 0.0});
        pooled.routes = {{0, 1}, {2}};
        const DisruptionReference reference = DisruptionReference::of(pooled);
        check(reference.unit_of == std::vector<int>({0, 0, -1}),
              "a reference read off a plan leaves its unassigned pool out");
        DisruptionCost<PooledRoutes> cost(reference);
        pooled.routes = {{0, 1, 2}, {}};
        cost.on_reset(pooled);
        check(cost.cost(pooled, 0, {0, 1, 2}) == 0.0 && cost.cost(pooled, 1, {}) == 0.0,
              "routing an element the reference left in the pool costs nothing");
    }
    DisruptionCost<Tasks> empty;
    empty.on_reset(s);
    check(empty.cost(s, 0, {0, 1}) == 0.0, "a constraint without a reference costs nothing");
    std::printf("\n");
}

}  // namespace

int main() {
    verifyByHand();
    verifyUnassignedValue();
    verifyAssignment();
    verifySequence();
    verifyMismatch();
    std::printf("%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures,
                failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
