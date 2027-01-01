// Tests of the kicks out of a local optimum: ruin and recreate, custom repairs and list kicks.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <numeric>
#include <random>
#include <string>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/utils/random.hpp"
#include "fixtures.hpp"

using namespace engine_test;

namespace {

void testLnsEscapesLocalOptimum(const Score& optimum) {
    std::printf("== LNS: ruin & recreate escapes local optima ==\n");
    // Hill climbing alone gets stuck here; with LNS kicks it must reach the optimum.
    optimaru::Settings config;
    // Only the step limit may bind, or a slow runner stops at another step and the check depends on
    // the machine. The time limit is there so the run cannot hang.
    config.stop.time_limit = std::chrono::minutes(10);
    config.stop.step_limit = 100000;
    config.acceptance.rule = optimaru::AcceptanceRule::HillClimbing;
    config.perturbation.enabled = true;
    config.perturbation.unimproved_step_trigger = 200;
    // Ruin 2-4 of the 6 entities per kick; the default 10-30% would remove one, too few to escape.
    config.perturbation.min_ruin_fraction = 0.34;
    config.perturbation.max_ruin_fraction = 0.67;
    // Ten seeds: about half of them reach the optimum within the budget. Hill climbing alone
    // reaches it on none.
    int reached = 0;
    for (std::uint64_t seed = 0; seed < 10; ++seed) {
        TaskAssignment probe = buildTaskInstance();
        config.run.seed = seed;
        TaskAssignmentCalculator calculator;
        const Score result = optimaru::Solver<TaskAssignment>(config).solve(probe, calculator);
        if (result == optimum && fullScore(probe) == optimum) ++reached;
    }
    std::printf("    the optimum on %d of 10 seeds\n", reached);
    check(reached >= 3, "hill climbing + LNS reaches the global optimum");

    // The same under ScoreChecks::Full: ruin and recreate must keep the incremental score
    // consistent.
    TaskAssignment s2 = buildTaskInstance();
    config.stop.step_limit = 3000;
    config.perturbation.unimproved_step_trigger = 50;
    config.run.score_checks = optimaru::ScoreChecks::Full;
    TaskAssignmentCalculator calculator2;
    bool threw = false;
    try {
        optimaru::Solver<TaskAssignment>(config).solve(s2, calculator2);
    } catch (const optimaru::ScoreMismatchError&) {
        threw = true;
    }
    check(!threw, "assignment-shape ruin & recreate passes ScoreChecks::Full");

    // A kick ruins the drawn share, at most n - 1 and the maximum, and never none.
    check(optimaru::kick_ruin_count(7, 10, 60) == 7, "a kick ruins the share it drew");
    check(optimaru::kick_ruin_count(20, 10, 60) == 9, "at most all but one");
    check(optimaru::kick_ruin_count(50, 100, 30) == 30, "at most the configured maximum");
    check(optimaru::kick_ruin_count(0, 10, 60) == 1, "at least one");
    check(optimaru::kick_ruin_count(0, 1, 60) == 1 && optimaru::kick_ruin_count(5, 1, 60) == 1,
          "one of a single entity or element");
    check(optimaru::kick_ruin_count(3, 10, 0) == 1 && optimaru::kick_ruin_count(3, 10, -4) == 1,
          "one with a maximum below one");

    // The destroy-repair move and the iterated local search have no maximum of their own.
    check(optimaru::clamp_ruin_count(7, 10) == 7, "a ruin removes the count it drew");
    check(optimaru::clamp_ruin_count(20, 10) == 9 && optimaru::clamp_ruin_count(0, 10) == 1,
          "at most all but one, at least one");
    check(optimaru::clamp_ruin_count(0, 1) == 1 && optimaru::clamp_ruin_count(5, 1) == 1,
          "one of a single entity or element");
    for (int n = 2; n <= 40; ++n)
        for (int drawn = -3; drawn <= 50; ++drawn)
            check(optimaru::clamp_ruin_count(drawn, n) == std::clamp(drawn, 1, n - 1),
                  "clamp_ruin_count matches the inline clamp for n >= 2");

    // One entity with the settings above: the kicks neither crash nor corrupt the score.
    TaskAssignment single;
    single.workerCount = 2;
    single.cost = {{5, 3}};
    single.assignment = {-1};
    TaskAssignmentCalculator calculator3;
    Score one;
    threw = false;
    try {
        one = optimaru::Solver<TaskAssignment>(config).solve(single, calculator3);
    } catch (const optimaru::ScoreMismatchError&) {
        threw = true;
    }
    check(!threw && single.assignment[0] == 1 && one == Score{0, -3.0},
          "kicks on a single entity leave it on its best value");
}

// Kicks on tours, half of them from the best tour: going back to it must rebuild the element index,
// or later moves edit the wrong places.
void testKicksOnTours() {
    std::printf("== kicks on tours, from the current one and the best one ==\n");
    bool threw = false, complete = true;
    for (std::uint64_t seed = 1; seed <= 4; ++seed) {
        TspSolution s = buildRandomTsp(1, 40);
        const int cities = optimaru::SolutionTraits<TspSolution>::element_count(s);
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::minutes(10);
        config.stop.step_limit = 20000;
        config.perturbation.enabled = true;
        config.perturbation.unimproved_step_trigger = 50;
        config.run.score_checks = optimaru::ScoreChecks::Full;
        config.run.seed = seed;
        TspCalculator calculator;
        try {
            optimaru::Solver<TspSolution>(config).solve(s, calculator);
        } catch (const optimaru::ScoreMismatchError&) {
            threw = true;
        }
        std::vector<int> seen;
        for (int l = 0; l < optimaru::SolutionTraits<TspSolution>::list_count(s); ++l) {
            for (int i = 0; i < optimaru::SolutionTraits<TspSolution>::list_size(s, l); ++i)
                seen.push_back(optimaru::SolutionTraits<TspSolution>::element_at(s, l, i));
        }
        std::sort(seen.begin(), seen.end());
        complete = complete && static_cast<int>(seen.size()) == cities &&
                   std::adjacent_find(seen.begin(), seen.end()) == seen.end();
    }
    check(!threw, "every score passes ScoreChecks::Full");
    check(complete, "every city is on the tour once");
}

// A custom repair (Solver::add_repair_operator) joins the greedy one in the destroy-repair move and
// the kick; every step is checked against a full recompute.
void testCustomRepair() {
    std::printf("== a custom repair operator ==\n");
    struct AppendRepair final : optimaru::RepairOperator<TspSolution> {
        explicit AppendRepair(int& calls) : calls_(calls) {}
        const char* name() const override { return "append"; }
        void recreate(optimaru::RepairContext<TspSolution>& ctx, std::vector<int> ruined,
                      std::mt19937_64& rng) override {
            ++calls_;
            for (int e : ruined) {
                // Into the shorter list, at its end; a draw picks the list on a tie.
                const auto& routes = ctx.editor.solution().routes;
                int list = routes[0].size() < routes[1].size() ? 0 : 1;
                if (routes[0].size() == routes[1].size()) list = optimaru::random_index(rng, 2);
                ctx.index.insert_at(ctx.editor, list,
                                    static_cast<int>(routes[static_cast<std::size_t>(list)].size()),
                                    e);
            }
        }
        int& calls_;
    };
    {
        optimaru::Settings config;
        std::mt19937_64 rng(1);
        optimaru::Neighborhoods nearby;
        optimaru::ElementIndex<TspSolution> index;
        optimaru::GreedyRepair<TspSolution> greedy(index, nearby, config.ruin_recreate);
        const std::vector<optimaru::CustomRepair<TspSolution>> none;
        optimaru::RepairPool<TspSolution> pool(greedy, index, nearby, config.ruin_recreate, none);
        const std::mt19937_64 before = rng;
        check(pool.size() == 1 && pool.selector() == nullptr && pool.make_selector() == nullptr &&
                      pool.select(pool.selector(), rng) == 0 && rng == before,
              "no custom repair: the greedy one, and nothing drawn");
    }
    int calls = 0;
    TspSolution s = buildTsp(2);
    optimaru::Settings config;
    config.stop.time_limit = std::chrono::seconds(10);
    config.stop.step_limit = 4000;
    config.run.seed = 5;
    config.run.score_checks = optimaru::ScoreChecks::Full;
    config.strategies.ruin_recreate_weight = 1.0;
    config.perturbation.enabled = true;
    config.perturbation.unimproved_step_trigger = 200;
    TspCalculator calculator;
    optimaru::Solver<TspSolution> solver(config);
    solver.add_repair_operator(std::make_unique<AppendRepair>(calls));
    bool threw = false;
    Score result{0, 0};
    try {
        result = solver.solve(s, calculator);
    } catch (const optimaru::ScoreMismatchError&) {
        threw = true;
    }
    std::vector<int> all;
    for (const auto& r : s.routes) all.insert(all.end(), r.begin(), r.end());
    std::sort(all.begin(), all.end());
    bool whole = all.size() == s.city.size();
    for (std::size_t i = 0; whole && i < all.size(); ++i) whole = all[i] == static_cast<int>(i);
    check(calls > 0, "the custom repair is drawn (" + std::to_string(calls) + " times)");
    check(!threw && whole, "every element placed once, every step checked in full");
    check(std::fabs(-result.soft - (routeLength(s, s.routes[0]) + routeLength(s, s.routes[1]))) <
                  1e-9,
          "the returned score matches a recompute");
}

// The SISR ruin caps a string at the average length of the routes in use, without the idle
// vehicles.
void testSisrStringCap() {
    std::printf("== the SISR string cap ==\n");
    TspSolution s;
    for (int i = 0; i < 20; ++i) s.city.emplace_back(static_cast<double>(i), 0.0);
    s.routes.assign(10, {});  // one route of 20 visits, nine idle vehicles
    for (int i = 0; i < 20; ++i) s.routes[0].push_back(i);
    TspCalculator objective;
    optimaru::Editor<TspSolution> editor(s, objective);
    optimaru::Neighborhoods nearby;
    nearby.build(20, 5, [&s](int a, int b) { return dist(s, a, b); });
    std::vector<int> list(20, 0), position(20);
    std::iota(position.begin(), position.end(), 0);
    optimaru::OperatorContext<TspSolution> ctx{editor, nearby, list, position};
    optimaru::SisrRuin<TspSolution> ruin(1, 12);
    std::mt19937_64 rng(7);
    std::size_t longest = 0;
    for (int draw = 0; draw < 200; ++draw) {
        longest = std::max(longest, ruin.select_ruin_set(ctx, 20, rng).size());
    }
    // Over all ten lists the average would be 2; over the one in use it is 20, so the operator's
    // own bound of 12 applies.
    check(longest == 12, "the string cap counts only the routes in use");

    // With a larger bound the average caps the string: routes of 10 and 4 visits among eight idle
    // vehicles average 7.
    TspSolution two;
    for (int i = 0; i < 14; ++i) two.city.emplace_back(static_cast<double>(i), 0.0);
    two.routes.assign(10, {});
    for (int i = 0; i < 10; ++i) two.routes[0].push_back(i);
    for (int i = 10; i < 14; ++i) two.routes[1].push_back(i);
    TspCalculator twoRoutes;
    optimaru::Editor<TspSolution> twoEditor(two, twoRoutes);
    optimaru::Neighborhoods twoNearby;
    twoNearby.build(14, 5, [&two](int a, int b) { return dist(two, a, b); });
    std::vector<int> twoList(14), twoPosition(14);
    for (int i = 0; i < 14; ++i) {
        twoList[i] = i < 10 ? 0 : 1;
        twoPosition[i] = i < 10 ? i : i - 10;
    }
    optimaru::OperatorContext<TspSolution> twoCtx{twoEditor, twoNearby, twoList, twoPosition};
    optimaru::SisrRuin<TspSolution> wide(1, 50);
    longest = 0;
    for (int draw = 0; draw < 400; ++draw) {
        longest = std::max(longest, wide.select_ruin_set(twoCtx, 14, rng).size());
    }
    check(longest == 7, "the cap is the average length of the routes in use");
}

// The worst ruin ranks entities of equal gain by index, so a seed gives the same plan with every
// standard library.
void testWorstRuinTies() {
    std::printf("== the worst ruin among equal gains ==\n");
    const int tasks = 200;
    TaskAssignment s;
    s.workerCount = 1;
    for (int t = 0; t < tasks; ++t) s.cost.push_back({1 + t % 3});
    s.assignment.assign(tasks, 0);
    TaskAssignmentCalculator objective;
    optimaru::Editor<TaskAssignment> editor(s, objective);
    const optimaru::Neighborhoods nearby;
    const std::vector<int> none;
    optimaru::OperatorContext<TaskAssignment> ctx{editor, nearby, none, none};
    optimaru::WorstRuin<TaskAssignment> ruin;

    std::vector<int> ranked;  // what costs 3, then 2, then 1, each by index
    for (int rest = 2; rest >= 0; --rest)
        for (int t = rest; t < tasks; t += 3) ranked.push_back(t);
    std::mt19937_64 rng(3), same(3);
    std::vector<int> expected;
    for (int i = 0; i < 40; ++i) {
        const auto at = static_cast<std::size_t>(std::pow(optimaru::random_unit(same), 3.0) *
                                                 static_cast<double>(ranked.size()));
        expected.push_back(ranked[at]);
        ranked.erase(ranked.begin() + static_cast<std::ptrdiff_t>(at));
    }
    check(ruin.select_ruin_set(ctx, 40, rng) == expected, "equal gains keep the entities' order");
}

}  // namespace

int main() {
    const Score optimum = bruteForceOptimum(buildTaskInstance());
    testLnsEscapesLocalOptimum(optimum);
    testCustomRepair();
    testSisrStringCap();
    testWorstRuinTies();
    testKicksOnTours();
    std::printf("%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures,
                failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
