// Tests of the moves and of how they are drawn: the move table, custom moves and extensions, nearby
// selection, expanded moves and pins.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/move/custom/move_extension.hpp"
#include "optimaru/move/move_table.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solver.hpp"
#include "fixtures.hpp"

using namespace engine_test;

namespace {

double bruteForceTspOptimum(const TspSolution& s) {
    std::vector<int> perm(s.city.size() - 1);
    std::iota(perm.begin(), perm.end(), 1);  // city 0 fixed first (cycle symmetry)
    double best = std::numeric_limits<double>::infinity();
    do {
        std::vector<int> route{0};
        route.insert(route.end(), perm.begin(), perm.end());
        best = std::min(best, routeLength(s, route));
    } while (std::next_permutation(perm.begin(), perm.end()));
    return best;
}

void testListVariable() {
    std::printf("== sequence: TSP construction + local search ==\n");
    const double optimum = bruteForceTspOptimum(buildTsp(1));
    {  // Single route: cheapest-insertion CH + LS must find the optimal tour.
        TspSolution s = buildTsp(1);
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(10);
        config.stop.step_limit = 300000;
        config.run.seed = 3;
        TspCalculator calculator;
        Score result = optimaru::Solver<TspSolution>(config).solve(s, calculator);
        bool allAssigned = s.routes[0].size() == s.city.size();
        check(allAssigned && std::fabs(-result.soft - optimum) < 1e-9,
              "single-route TSP reaches brute-force optimum (" + std::to_string(optimum) + ")");
        check(std::fabs(routeLength(s, s.routes[0]) - optimum) < 1e-9,
              "returned tour really has the optimal length");
    }
    {  // Two routes under ScoreChecks::Full: exercises relocate/swap/2-opt across
        // lists with every step verified against a full recompute.
        TspSolution s = buildTsp(2);
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(10);
        config.stop.step_limit = 3000;
        config.run.score_checks = optimaru::ScoreChecks::Full;
        TspCalculator calculator;
        bool threw = false;
        Score result{0, 0};
        try {
            result = optimaru::Solver<TspSolution>(config).solve(s, calculator);
        } catch (const optimaru::ScoreMismatchError&) {
            threw = true;
        }
        std::vector<int> all;
        for (const auto& r : s.routes) all.insert(all.end(), r.begin(), r.end());
        std::sort(all.begin(), all.end());
        bool conserved = all.size() == s.city.size();
        for (std::size_t i = 0; conserved && i < all.size(); ++i)
            conserved = (all[i] == static_cast<int>(i));
        double recomputed = routeLength(s, s.routes[0]) + routeLength(s, s.routes[1]);
        check(!threw, "list moves pass ScoreChecks::Full (2 routes)");
        check(conserved, "every element assigned exactly once after solving");
        check(std::fabs(-result.soft - recomputed) < 1e-9, "returned score matches recompute");
    }
}

class PinnedTasksCalculator final : public optimaru::Objective<PinnedTasks> {
public:
    void rebuild(PinnedTasks& solution) override {
        solution_ = &solution;
        cost_ = 0;
        for (int w : solution.assignment) cost_ += std::max(w, 0);
    }
    void before_assign(int e) override { cost_ -= std::max(solution_->assignment[e], 0); }
    void after_assign(int e) override { cost_ += std::max(solution_->assignment[e], 0); }
    Score score() override { return {0, -static_cast<double>(cost_)}; }

private:
    PinnedTasks* solution_ = nullptr;
    long cost_ = 0;
};

// A caller's operator. `calls` shows whether the engine gave it a turn.
class AnyTaskMove final : public optimaru::MoveOperator<PinnedTasks> {
public:
    explicit AnyTaskMove(int& calls) : calls_(calls) {}
    const char* name() const override { return "anyTask"; }
    bool apply(optimaru::OperatorContext<PinnedTasks>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        ++calls_;
        PinnedTasks& s = ctx.editor.solution();
        task_ = static_cast<int>(rng() % s.assignment.size());
        if (s.pinned[task_]) return false;
        previous_ = s.assignment[task_];
        ctx.editor.assign(task_, static_cast<int>(rng() % s.workerCount));
        entities.push_back(task_);
        return true;
    }
    void undo_last(optimaru::OperatorContext<PinnedTasks>& ctx) override {
        ctx.editor.assign(task_, previous_);
    }

private:
    int& calls_;
    int task_ = 0;
    int previous_ = 0;
};

PinnedTasks solvePinned(std::vector<int> assignment, std::vector<char> pinned, int* customCalls) {
    PinnedTasks s{6, std::move(assignment), std::move(pinned)};
    optimaru::Settings config;
    config.stop.step_limit = 4000;
    config.run.seed = 3;
    config.run.score_checks = optimaru::ScoreChecks::Full;
    config.strategies.descent_weight = 0.05;
    config.custom_moves.share = 0.3;
    config.perturbation.unimproved_step_trigger = 20;
    config.strategies.ruin_recreate_weight = 0.1;
    optimaru::Solver<PinnedTasks> solver(config);
    if (customCalls != nullptr)
        solver.add_move_operator(std::make_unique<AnyTaskMove>(*customCalls));
    PinnedTasksCalculator calculator;
    solver.solve(s, calculator);
    return s;
}

template <typename Solve>
bool refusesPinnedWithoutValue(Solve&& solve) {
    try {
        solve();
    } catch (const std::invalid_argument& error) {
        return std::string(error.what()) == "entity 1 is pinned but has no value";
    }
    return false;
}

void testPinnedEntities() {
    std::printf("== assignment: pinned entities ==\n");
    const std::vector<int> high{5, 4, 5, 3, 5, 4, 5, 2};

    int calls = 0;
    PinnedTasks all = solvePinned(high, std::vector<char>(high.size(), 1), &calls);
    check(all.assignment == high, "all pinned: every value kept");
    check(calls == 0, "all pinned: no custom operator runs");

    PinnedTasks reported{6, high, std::vector<char>(high.size(), 1)};
    optimaru::Settings reporting;
    std::vector<double> softScores;
    reporting.run.on_new_best = [&](std::int64_t, const Score& score) {
        softScores.push_back(score.soft);
    };
    PinnedTasksCalculator reportingCalculator;
    optimaru::Solver<PinnedTasks>(reporting).solve(reported, reportingCalculator);
    check(softScores == std::vector<double>{-33.0},
          "all pinned: on_new_best reports the score once");

    std::vector<char> allButOne(high.size(), 1);
    allButOne[3] = 0;
    std::vector<int> oneFree = high;
    oneFree[3] = 0;
    check(solvePinned(high, allButOne, nullptr).assignment == oneFree,
          "one free entity: it moves, no pin does");

    std::vector<char> half(high.size(), 0);
    std::vector<int> expected(high.size(), 0);
    for (std::size_t e = 0; e < high.size(); e += 2) {
        half[e] = 1;
        expected[e] = high[e];
    }
    check(solvePinned(high, half, nullptr).assignment == expected,
          "half pinned: pins kept, the rest optimal");

    std::vector<int> freeUnassigned = high;
    freeUnassigned[3] = -1;
    check(solvePinned(freeUnassigned, allButOne, nullptr).assignment == oneFree,
          "construction places an unassigned entity that is not pinned");

    std::vector<int> pinnedUnassigned = high;
    pinnedUnassigned[1] = -1;
    check(refusesPinnedWithoutValue([&] { solvePinned(pinnedUnassigned, allButOne, nullptr); }),
          "a pinned entity with no value is refused");

    // An exception on another thread would end the process, so a multi-start must refuse before it
    // starts one.
    PinnedTasks multiStart{6, pinnedUnassigned, allButOne};
    optimaru::Settings threaded;
    threaded.run.parallel_starts = 2;
    optimaru::Solver<PinnedTasks> multiStartSolver(threaded);
    check(refusesPinnedWithoutValue([&] {
              multiStartSolver.solve_multistart(
                      multiStart, [] { return std::make_unique<PinnedTasksCalculator>(); });
          }),
          "multi-start refuses it on the calling thread");

    PinnedTasks noValues{0, pinnedUnassigned, allButOne};
    PinnedTasksCalculator noValuesCalculator;
    check(refusesPinnedWithoutValue([&] {
              optimaru::Solver<PinnedTasks>(optimaru::Settings{})
                      .solve(noValues, noValuesCalculator);
          }),
          "an empty value range does not skip the check");
}

void testRouletteWheelSelector() {
    std::printf("== LNS: roulette-wheel operator selection adapts ==\n");
    optimaru::RouletteWheelSelector selector(3, {33.0, 9.0, 3.0, 0.0}, 0.8);
    for (int i = 0; i < 50; ++i) {
        selector.update(1, optimaru::MoveOutcome::NewBest);
        selector.update(0, optimaru::MoveOutcome::Rejected);
        selector.update(2, optimaru::MoveOutcome::Rejected);
    }
    std::mt19937_64 rng(1);
    int picks[3] = {0, 0, 0};
    for (int i = 0; i < 3000; ++i) ++picks[selector.select(rng)];
    check(picks[1] > 2500,
          "rewarded operator dominates selection (" + std::to_string(picks[1]) + "/3000)");
}

template <typename Solution>
class CountingMove final : public optimaru::MoveOperator<Solution> {
public:
    explicit CountingMove(int& calls) : calls_(calls) {}
    const char* name() const override { return "counting"; }
    bool apply(optimaru::OperatorContext<Solution>&, std::mt19937_64&, std::vector<int>&) override {
        ++calls_;
        return false;
    }
    void undo_last(optimaru::OperatorContext<Solution>&) override {}

private:
    int& calls_;
};

void testCustomMoveProbability() {
    std::printf("== Local search: the share of custom moves ==\n");
    auto run = [](double probability) {
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::minutes(1);
        config.stop.step_limit = 1000;
        config.perturbation.enabled = false;
        config.custom_moves.share = probability;
        config.run.seed = 7;
        int calls = 0;
        optimaru::Solver<TaskAssignment> solver(config);
        solver.add_move_operator(std::make_unique<CountingMove<TaskAssignment>>(calls));
        TaskAssignmentCalculator calculator;
        solver.solve(s, calculator);
        return calls;
    };

    check(run(0.0) == 0, "share 0 never draws a custom move");
    check(run(1.0) > 0, "share 1 lets the selector draw them on every step");
}

// A build's move extension (move/custom/move_extension.hpp): every engine of the solution type,
// each start included, adds its moves once before its first solve.
std::atomic<int> extensionCalls{0};
thread_local int extensionMoveCallsHere = 0;

// The registration form docs/build-extensions.md gives a build's header: an inline variable at
// namespace scope, initialized while the program loads.
struct RegistrationProbe {};
class ProbeExtension final : public optimaru::MoveExtension<RegistrationProbe> {
public:
    void add_moves(optimaru::Solver<RegistrationProbe>&, const RegistrationProbe&) override {}
};
inline const bool probeRegistered = optimaru::register_move_extension<ProbeExtension>();

class CountingExtension final : public optimaru::MoveExtension<TaskAssignment> {
public:
    void add_moves(optimaru::Solver<TaskAssignment>& engine, const TaskAssignment&) override {
        ++extensionCalls;
        engine.add_move_operator(
                std::make_unique<CountingMove<TaskAssignment>>(extensionMoveCallsHere));
    }
};

class IdleExtension final : public optimaru::MoveExtension<TaskAssignment> {
public:
    void add_moves(optimaru::Solver<TaskAssignment>&, const TaskAssignment&) override {
        ++extensionCalls;
    }
};

// Leaves no extension registered for the tests after it, also when a check throws.
struct ClearExtensions {
    ~ClearExtensions() { optimaru::MoveExtensions<TaskAssignment>::clear(); }
};

void testMoveExtension() {
    std::printf("== A build's move extension ==\n");
    check(!optimaru::MoveExtensions<RegistrationProbe>::empty(),
          "a build header's one-line registration runs at load");
    optimaru::Settings config;
    config.stop.time_limit = std::chrono::minutes(1);
    config.stop.step_limit = 1000;
    config.perturbation.enabled = false;
    config.custom_moves.share = 1.0;
    config.run.seed = 7;
    auto solveOnce = [&config]() {
        TaskAssignment s = buildTaskInstance();
        optimaru::Solver<TaskAssignment> solver(config);
        TaskAssignmentCalculator calculator;
        solver.solve(s, calculator);
        return s;
    };

    const TaskAssignment before = solveOnce();
    check(optimaru::MoveExtensions<TaskAssignment>::empty(), "nothing registered by default");
    ClearExtensions clearAtEnd;

    // An extension that adds nothing leaves the search as it was.
    extensionCalls = 0;
    optimaru::register_move_extension<IdleExtension>();
    check(solveOnce().assignment == before.assignment,
          "an extension that adds nothing changes nothing");
    check(extensionCalls == 1, "... and is called once");
    optimaru::MoveExtensions<TaskAssignment>::clear();

    check(optimaru::register_move_extension<CountingExtension>(), "register returns true");
    extensionCalls = 0;
    extensionMoveCallsHere = 0;
    {
        TaskAssignment s = buildTaskInstance();
        optimaru::Solver<TaskAssignment> solver(config);
        TaskAssignmentCalculator calculator;
        solver.solve(s, calculator);
        check(extensionCalls == 1, "the extension adds its moves once per engine");
        check(extensionMoveCallsHere > 0, "the extension's move is drawn");
        solver.solve(s, calculator);
        check(extensionCalls == 1, "a second solve of the same engine adds nothing");
    }

    extensionCalls = 0;
    {
        optimaru::Settings multi = config;
        multi.run.parallel_starts = 3;
        TaskAssignment s = buildTaskInstance();
        optimaru::Solver<TaskAssignment> solver(multi);
        solver.solve_multistart(s, [] { return std::make_unique<TaskAssignmentCalculator>(); });
        check(extensionCalls == 3, "every start of a multi-start run gets the moves");
    }
}

// The boosted solver gets only half the outer steps, because its LNS polish moves are extra
// evaluations; it beat plain local search on each of five seeds.
void testNearbyAndLnsOnRandomTsp() {
    std::printf("== sequence: nearby selection + LNS on random TSP (100 cities) ==\n");

    auto solveWith = [&](bool performanceFeatures) {
        TspSolution s = buildRandomTsp(1, 100);
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(60);
        config.stop.step_limit = performanceFeatures ? 200000 : 400000;  // fairness: see above
        config.run.seed = 11;
        if (performanceFeatures) {
            TspSolution ref = s;  // meter closes over the coordinates
            config.selection.nearby.distance = [ref](int a, int b) { return dist(ref, a, b); };
            config.selection.nearby.size = 10;
            config.perturbation.enabled = true;  // trigger/polish: engine defaults
        }
        TspCalculator calculator;
        Score result = optimaru::Solver<TspSolution>(config).solve(s, calculator);
        return -result.soft;  // tour length
    };

    double plain = solveWith(false);
    double boosted = solveWith(true);
    std::printf("    plain LS (400k steps) tour = %.3f, nearby+LNS (200k steps) tour = %.3f\n",
                plain, boosted);
    check(boosted < plain - 1e-9, "nearby+LNS beats plain LS with half the outer step budget");

    // 2 routes with nearby + LNS under ScoreChecks::Full; ruin and recreate must not lose or
    // duplicate visits.
    TspSolution s = buildRandomTsp(2, 24);
    optimaru::Settings config;
    config.stop.time_limit = std::chrono::seconds(30);
    config.stop.step_limit = 3000;
    config.run.seed = 5;
    TspSolution ref = s;
    config.selection.nearby.distance = [ref](int a, int b) { return dist(ref, a, b); };
    config.perturbation.enabled = true;
    config.perturbation.unimproved_step_trigger = 100;
    config.perturbation.polish_steps = 50;  // keep ScoreChecks::Full (full recompute per move) fast
    config.run.score_checks = optimaru::ScoreChecks::Full;
    TspCalculator calculator;
    bool threw = false;
    try {
        optimaru::Solver<TspSolution>(config).solve(s, calculator);
    } catch (const optimaru::ScoreMismatchError&) {
        threw = true;
    }
    std::vector<int> all;
    for (const auto& r : s.routes) all.insert(all.end(), r.begin(), r.end());
    std::sort(all.begin(), all.end());
    bool conserved = all.size() == s.city.size();
    for (std::size_t i = 0; conserved && i < all.size(); ++i) {
        conserved = (all[i] == static_cast<int>(i));
    }
    check(!threw, "sequence nearby moves + ruin & recreate pass ScoreChecks::Full");
    check(conserved, "elements conserved through ruin & recreate");
}

// NeighborSettings::position: the lists by distance |a - b|, equal ones by index, as build() makes
// them from every pair.
void testNearbyListsOnALine() {
    std::printf("== nearby lists of positions on a line ==\n");
    std::mt19937_64 rng(11);
    int different = 0;
    for (int round = 0; round < 500; ++round) {
        const int n = static_cast<int>(rng() % 40);
        const int k = static_cast<int>(rng() % 45);
        const int values = 1 + static_cast<int>(rng() % 60);  // few values: many ties
        std::vector<double> at(static_cast<std::size_t>(n));
        for (double& x : at) x = static_cast<double>(rng() % values) - 20.0;
        optimaru::Neighborhoods pairs, line;
        pairs.build(n, k, [&](int i, int j) { return std::abs(at[i] - at[j]); });
        line.build_on_line(n, k, [&](int i) { return at[i]; });
        for (int i = 0; n > 1 && i < n; ++i) different += pairs.of(i) != line.of(i);
        different += pairs.enabled() != line.enabled();
    }
    check(different == 0, "500 random lines give the lists of the pairwise distance");

    // Whole groups at one position, each longer than the lists.
    std::vector<double> at(600);
    for (double& x : at) x = static_cast<double>(rng() % 3);
    optimaru::Neighborhoods pairs, line;
    pairs.build(600, 20, [&](int i, int j) { return std::abs(at[i] - at[j]); });
    line.build_on_line(600, 20, [&](int i) { return at[i]; });
    different = 0;
    for (int i = 0; i < 600; ++i) different += pairs.of(i) != line.of(i);
    check(different == 0, "groups longer than the lists give the same lists");

    for (const double bad :
         {std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        at[7] = bad;
        bool refused = false;
        try {
            line.build_on_line(600, 20, [&](int i) { return at[i]; });
        } catch (const std::invalid_argument&) {
            refused = true;
        }
        check(refused, "a position that is not finite is refused");
    }
}

void testFailingCustomMoveCostsNoSteps() {
    std::printf("== Local search: a custom move that finds nothing ==\n");
    // A step on which the use case's move finds nothing (apply() returns false) goes to the move
    // mix. With an operator that always fails, the search must improve at least half as much as
    // without it.
    const auto run = [](bool with_failing_move, std::int64_t steps, int& calls) {
        TspSolution s = buildRandomTsp(1, 100);
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::minutes(1);
        config.stop.step_limit = steps;
        config.perturbation.enabled = false;
        config.custom_moves.share = 1.0;
        config.run.seed = 7;
        optimaru::Solver<TspSolution> solver(config);
        if (with_failing_move)
            solver.add_move_operator(std::make_unique<CountingMove<TspSolution>>(calls));
        TspCalculator calculator;
        return solver.solve(s, calculator);
    };
    int unused = 0, calls = 0;
    const Score start = run(false, 1, unused);
    const Score plain = run(false, 20000, unused);
    const Score failing = run(true, 20000, calls);
    std::printf(
            "    tour: construction %s, 20000 steps without the operator %s, with it %s "
            "(drawn %d times)\n",
            start.str().c_str(), plain.str().c_str(), failing.str().c_str(), calls);
    check(calls > 0 && failing.soft - start.soft >= 0.5 * (plain.soft - start.soft),
          "an operator that always fails costs the search no steps");
}

void testExpandedMoves() {
    std::printf("== Moves: Or-opt + tail swap (2-opt*) ==\n");
    {  // 2 routes with the full move mix under ScoreChecks::Full + conservation.
        TspSolution s = buildRandomTsp(2, 24);
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(30);
        config.stop.step_limit = 4000;
        config.run.seed = 5;
        config.moves.or_opt_weight = 0.2;
        config.moves.tail_swap_weight = 0.2;
        config.moves.cross_exchange_weight = 0.2;
        config.run.score_checks = optimaru::ScoreChecks::Full;
        TspCalculator calculator;
        bool threw = false;
        try {
            optimaru::Solver<TspSolution>(config).solve(s, calculator);
        } catch (const optimaru::ScoreMismatchError&) {
            threw = true;
        }
        std::vector<int> all;
        for (const auto& r : s.routes) all.insert(all.end(), r.begin(), r.end());
        std::sort(all.begin(), all.end());
        bool conserved = all.size() == s.city.size();
        for (std::size_t i = 0; conserved && i < all.size(); ++i) {
            conserved = (all[i] == static_cast<int>(i));
        }
        check(!threw, "Or-opt + tail swap pass ScoreChecks::Full (2 routes)");
        check(conserved, "elements conserved with the expanded move mix");
    }
    {  // Single route: expanded mix still reaches the brute-force optimum
        // (tail swap auto-disables with one list).
        TspSolution s = buildTsp(1);
        const double optimum = bruteForceTspOptimum(buildTsp(1));
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(10);
        config.stop.step_limit = 300000;
        config.run.seed = 3;
        config.moves.or_opt_weight = 0.2;
        config.moves.tail_swap_weight = 0.2;
        config.moves.cross_exchange_weight = 0.2;
        TspCalculator calculator;
        optimaru::Score result = optimaru::Solver<TspSolution>(config).solve(s, calculator);
        check(std::fabs(-result.soft - optimum) < 1e-9,
              "expanded move mix still reaches the TSP optimum");
    }
}

// The operators a solve draws among, per shape (RuinPool, BuiltinStrategies): one that can do
// nothing on a shape is not registered there, since it would waste draws.
template <typename Solution>
std::pair<std::size_t, std::size_t> operatorCounts(const optimaru::Settings& config) {
    const std::vector<std::unique_ptr<optimaru::RuinOperator<Solution>>> custom;
    optimaru::Neighborhoods nearby;
    // Never filled: the constructors below only keep a reference to it.
    optimaru::ElementIndex<Solution> index;
    optimaru::GreedyRepair<Solution> repair(index, nearby, config.ruin_recreate,
                                            config.unassigned_list);
    optimaru::RuinPool<Solution> ruins(config.ruin_recreate, custom);
    const std::vector<optimaru::CustomRepair<Solution>> no_repairs;
    optimaru::RepairPool<Solution> repairs(repair, index, nearby, config.ruin_recreate, no_repairs);
    optimaru::BuiltinStrategies<Solution> strategies(config, nearby, index, repairs, ruins);
    return {ruins.operators().size(), strategies.size()};
}

void testOperatorPools() {
    std::printf("== the operators of a solve, per shape ==\n");
    optimaru::Settings config;
    config.ruin_recreate.sisr_ruin = true;
    config.ruin_recreate.route_ruin = true;
    config.strategies.route_elimination_weight = 0.1;
    config.strategies.ejection_chain_weight = 0.05;
    config.strategies.iterated_local_search_weight = 0.05;
    config.strategies.descent_weight = 0.03;
    config.strategies.ruin_recreate_weight = 0.05;
    const auto assignment = operatorCounts<TaskAssignment>(config);
    check(assignment.first == 3, "assignment: random, related and worst ruin only");
    check(assignment.second == 2, "assignment: descent and the destroy-repair move only");
    const auto sequence = operatorCounts<TspSolution>(config);
    check(sequence.first == 5, "sequence: the SISR and route ruins join");
    check(sequence.second == 5, "sequence: all five strategies");
    config.ruin_recreate.sisr_ruin = false;
    config.strategies.descent_weight = 0.0;
    const auto fewer = operatorCounts<TspSolution>(config);
    check(fewer.first == 4 && fewer.second == 4, "a ruin or a strategy switched off is left out");
}

// Solver::add_ruin_recreate_move: a draw ruins with the given ruin and recreates with the given
// repair, and neither joins the pools of the built-in ruin and recreate. By default
// select_ruin_set_of_mean spreads a count around the mean; SISR draws a number of strings.
void testPairedRuinRecreateMove() {
    std::printf("== a paired ruin-and-recreate move ==\n");
    struct CountingRuin final : optimaru::RuinOperator<TspSolution> {
        explicit CountingRuin(int& calls) : calls_(calls) {}
        const char* name() const override { return "countingRuin"; }
        std::vector<int> select_ruin_set(optimaru::OperatorContext<TspSolution>& ctx,
                                         int ruin_count, std::mt19937_64& rng) override {
            ++calls_;
            return random_.select_ruin_set(ctx, ruin_count, rng);
        }
        optimaru::RandomRuin<TspSolution> random_;
        int& calls_;
    };
    struct AppendRepair final : optimaru::RepairOperator<TspSolution> {
        explicit AppendRepair(int& calls) : calls_(calls) {}
        const char* name() const override { return "append"; }
        void recreate(optimaru::RepairContext<TspSolution>& ctx, std::vector<int> ruined,
                      std::mt19937_64&) override {
            ++calls_;
            for (int e : ruined) {
                const auto& routes = ctx.editor.solution().routes;
                const int list = routes[0].size() <= routes[1].size() ? 0 : 1;
                ctx.index.insert_at(ctx.editor, list,
                                    static_cast<int>(routes[static_cast<std::size_t>(list)].size()),
                                    e);
            }
        }
        int& calls_;
    };
    int ruins = 0;
    int repairs = 0;
    TspSolution s = buildTsp(2);
    optimaru::Settings config;
    config.stop.time_limit = std::chrono::seconds(10);
    config.stop.step_limit = 4000;
    config.run.seed = 5;
    config.run.score_checks = optimaru::ScoreChecks::Full;
    // The built-in ruin and recreate run too: they must never draw the pair.
    config.strategies.ruin_recreate_weight = 0.2;
    config.perturbation.enabled = true;
    config.perturbation.unimproved_step_trigger = 200;
    TspCalculator calculator;
    optimaru::Solver<TspSolution> solver(config);
    solver.add_ruin_recreate_move("pairedAppend", std::make_unique<CountingRuin>(ruins),
                                  std::make_unique<AppendRepair>(repairs),
                                  optimaru::RuinSize::up_to(3), 1.0);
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
    check(repairs > 0, "the paired move runs (" + std::to_string(repairs) + " times)");
    check(ruins == repairs, "its ruin and its repair run only as a pair");
    check(!threw && whole, "every element placed once, every step checked in full");
    check(std::fabs(-result.soft - (routeLength(s, s.routes[0]) + routeLength(s, s.routes[1]))) <
                  1e-9,
          "the returned score matches a recompute");

    auto refused = [&](optimaru::RuinSize size, double weight) {
        optimaru::Solver<TspSolution> other(config);
        try {
            other.add_ruin_recreate_move("bad", std::make_unique<CountingRuin>(ruins),
                                         std::make_unique<AppendRepair>(repairs), size, weight);
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    bool nullRefused = false;
    try {
        optimaru::Solver<TspSolution> other(config);
        other.add_ruin_recreate_move("bad", nullptr, std::make_unique<AppendRepair>(repairs),
                                     optimaru::RuinSize::up_to(2));
    } catch (const std::invalid_argument&) {
        nullRefused = true;
    }
    check(nullRefused && refused(optimaru::RuinSize::mean(nan), 1.0) &&
                  refused(optimaru::RuinSize::mean(inf), 1.0) &&
                  refused(optimaru::RuinSize::up_to(2), nan) &&
                  refused(optimaru::RuinSize::up_to(2), inf),
          "a missing operator, a NaN or infinite weight or mean is refused");
    check(refused(optimaru::RuinSize::up_to(0), 1.0) &&
                  refused(optimaru::RuinSize::mean(0.5), 1.0) &&
                  refused(optimaru::RuinSize::up_to(2), -1.0) &&
                  !refused(optimaru::RuinSize::mean(4.0), 0.0),
          "a ruin size below 1 or a negative weight is refused");

    // A mean-sized pair through solve(), every step checked in full: SISR without nearby lists, so
    // with its default rule.
    {
        int meanRepairs = 0;
        TspSolution m = buildTsp(2);
        TspCalculator meanCalculator;
        optimaru::Solver<TspSolution> meanSolver(config);
        meanSolver.add_ruin_recreate_move(
                "pairedSisr", std::make_unique<optimaru::SisrRuin<TspSolution>>(4, 3),
                std::make_unique<AppendRepair>(meanRepairs), optimaru::RuinSize::mean(4.0), 1.0);
        bool meanThrew = false;
        try {
            meanSolver.solve(m, meanCalculator);
        } catch (const optimaru::ScoreMismatchError&) {
            meanThrew = true;
        }
        std::size_t placed = 0;
        for (const auto& r : m.routes) placed += r.size();
        check(meanRepairs > 0 && !meanThrew && placed == m.city.size(),
              "a mean-sized pair runs under full score checks (" + std::to_string(meanRepairs) +
                      " times)");
    }

    // On the assignment shape SISR falls back to its default rule.
    {
        struct GreedyAgain final : optimaru::RepairOperator<TaskAssignment> {
            explicit GreedyAgain(int& calls) : calls_(calls) {}
            const char* name() const override { return "greedyAgain"; }
            void recreate(optimaru::RepairContext<TaskAssignment>& ctx, std::vector<int> ruined,
                          std::mt19937_64& rng) override {
                ++calls_;
                std::vector<int> unplaced = std::move(ruined);
                ctx.greedy.recreate(ctx.editor, unplaced, rng);
            }
            int& calls_;
        };
        int assignmentRepairs = 0;
        optimaru::Settings assignmentConfig;
        assignmentConfig.stop.time_limit = std::chrono::seconds(10);
        assignmentConfig.stop.step_limit = 2000;
        assignmentConfig.run.seed = 3;
        assignmentConfig.run.score_checks = optimaru::ScoreChecks::Full;
        TaskAssignment task = buildTaskInstance();
        TaskAssignmentCalculator taskCalculator;
        optimaru::Solver<TaskAssignment> taskSolver(assignmentConfig);
        taskSolver.add_ruin_recreate_move(
                "pairedTasks", std::make_unique<optimaru::SisrRuin<TaskAssignment>>(3, 3),
                std::make_unique<GreedyAgain>(assignmentRepairs), optimaru::RuinSize::mean(2.0));
        bool taskThrew = false;
        try {
            taskSolver.solve(task, taskCalculator);
        } catch (const optimaru::ScoreMismatchError&) {
            taskThrew = true;
        }
        bool assigned = true;
        for (int v : task.assignment) assigned = assigned && v >= 0;
        check(assignmentRepairs > 0 && !taskThrew && assigned,
              "a pair on the assignment shape runs under full score checks (" +
                      std::to_string(assignmentRepairs) + " times)");
    }

    // Ten routes of six visits on a line.
    TspSolution lines;
    for (int i = 0; i < 60; ++i) lines.city.emplace_back(static_cast<double>(i), 0.0);
    lines.routes.assign(10, {});
    std::vector<int> list(60), position(60);
    for (int i = 0; i < 60; ++i) {
        lines.routes[static_cast<std::size_t>(i / 6)].push_back(i);
        list[static_cast<std::size_t>(i)] = i / 6;
        position[static_cast<std::size_t>(i)] = i % 6;
    }
    TspCalculator lineObjective;
    optimaru::Editor<TspSolution> editor(lines, lineObjective);
    optimaru::Neighborhoods nearby;
    nearby.build(60, 59, [&lines](int a, int b) { return dist(lines, a, b); });
    optimaru::OperatorContext<TspSolution> ctx{editor, nearby, list, position};
    std::mt19937_64 rng(3);

    // The default rule: a count from 1 to 2 * mean - 1, averaging the mean.
    optimaru::RandomRuin<TspSolution> random;
    double total = 0.0;
    std::size_t widest = 0;
    const int draws = 4000;
    for (int i = 0; i < draws; ++i) {
        const std::size_t size = random.select_ruin_set_of_mean(ctx, 5.0, rng).size();
        total += static_cast<double>(size);
        widest = std::max(widest, size);
    }
    check(widest == 9 && std::fabs(total / draws - 5.0) < 0.2,
          "the default mean rule: 1 to 9 for a mean of 5, about 5 on average");

    // Strings of at most L = 3 and a mean of 10: up to 4 * 10 / (1 + 3) - 1 = 9 strings, one per
    // route.
    optimaru::SisrRuin<TspSolution> sisr(100, 3);
    std::size_t mostRoutes = 0;
    bool withinStrings = true;
    for (int i = 0; i < draws; ++i) {
        const std::vector<int> set = sisr.select_ruin_set_of_mean(ctx, 10.0, rng);
        std::map<int, int> perRoute;
        for (int e : set) ++perRoute[list[static_cast<std::size_t>(e)]];
        for (const auto& [route, count] : perRoute) withinStrings = withinStrings && count <= 3;
        mostRoutes = std::max(mostRoutes, perRoute.size());
    }
    check(withinStrings && mostRoutes == 9,
          "SISR's mean rule: up to 9 strings of at most 3 visits for a mean of 10");

    // Never every element: one route of three visits, strings of up to 5.
    TspSolution three;
    for (int i = 0; i < 3; ++i) three.city.emplace_back(static_cast<double>(i), 0.0);
    three.routes.assign(2, {});
    three.routes[0] = {0, 1, 2};
    std::vector<int> threeList = {0, 0, 0}, threePosition = {0, 1, 2};
    TspCalculator threeObjective;
    optimaru::Editor<TspSolution> threeEditor(three, threeObjective);
    optimaru::Neighborhoods threeNearby;
    threeNearby.build(3, 2, [&three](int a, int b) { return dist(three, a, b); });
    optimaru::OperatorContext<TspSolution> threeCtx{threeEditor, threeNearby, threeList,
                                                    threePosition};
    optimaru::SisrRuin<TspSolution> wideStrings(10, 5);
    std::size_t most = 0;
    for (int i = 0; i < 500; ++i) {
        most = std::max(most, wideStrings.select_ruin_set_of_mean(threeCtx, 20.0, rng).size());
    }
    check(most == 2, "SISR's mean rule takes at most n - 1 of the n elements");
    // A huge mean is kept to the candidates (no overflow) on both rules.
    const std::size_t hugeDefault = random.select_ruin_set_of_mean(threeCtx, 1e12, rng).size();
    const std::size_t hugeSisr = wideStrings.select_ruin_set_of_mean(threeCtx, 1e12, rng).size();
    check(hugeDefault >= 1 && hugeDefault <= 2 && hugeSisr >= 1 && hugeSisr <= 2,
          "a huge mean is kept below the number of candidates");

    // SISR's fallbacks: no nearby lists; no route in use (nothing to cut).
    optimaru::Neighborhoods none;
    optimaru::OperatorContext<TspSolution> farCtx{editor, none, list, position};
    bool fallbackOk = true;
    for (int i = 0; i < 200; ++i) {
        const std::size_t size = sisr.select_ruin_set_of_mean(farCtx, 10.0, rng).size();
        fallbackOk = fallbackOk && size >= 1 && size <= 19;
    }
    TspSolution idle;
    for (int i = 0; i < 6; ++i) idle.city.emplace_back(static_cast<double>(i), 0.0);
    idle.routes.assign(2, {});
    std::vector<int> idleList(6, -1), idlePosition(6, -1);
    TspCalculator idleObjective;
    optimaru::Editor<TspSolution> idleEditor(idle, idleObjective);
    optimaru::Neighborhoods idleNearby;
    idleNearby.build(6, 5, [&idle](int a, int b) { return dist(idle, a, b); });
    optimaru::OperatorContext<TspSolution> idleCtx{idleEditor, idleNearby, idleList, idlePosition};
    for (int i = 0; i < 200; ++i) {
        const std::size_t size = sisr.select_ruin_set_of_mean(idleCtx, 2.0, rng).size();
        fallbackOk = fallbackOk && size >= 1 && size <= 5;
    }
    check(fallbackOk, "SISR's fallbacks: the default rule without nearby lists or routes in use");
}

// The step's move table: one draw over every single move, each entry with its share of all steps.
void testMoveTable() {
    std::printf("== the move table ==\n");
    using Table = optimaru::MoveTable<TspSolution>;
    struct Named : optimaru::MoveOperator<TspSolution> {
        explicit Named(const char* name) : name_(name) {}
        const char* name() const override { return name_; }
        bool apply(optimaru::OperatorContext<TspSolution>&, std::mt19937_64&,
                   std::vector<int>&) override {
            return false;
        }
        void undo_last(optimaru::OperatorContext<TspSolution>&) override {}
        const char* name_;
    } a("a"), b("b"), own("own"), rare("rare");
    const std::vector<std::pair<const char*, double>> small = {{"relocate", 3.0}, {"twoOpt", 1.0}};
    const int draws = 200000;
    // The share of draws every entry gets, by name.
    auto shares = [&](Table& table) {
        std::mt19937_64 rng(7);
        std::map<std::string, double> share;
        for (int i = 0; i < draws; ++i) share[table.entries()[table.draw(rng)].name] += 1;
        for (auto& [name, count] : share) count /= draws;
        return share;
    };
    auto near = [](double x, double y) { return std::abs(x - y) < 0.005; };

    optimaru::Settings settings;
    settings.custom_moves.share = 0.6;
    optimaru::StrategyShares<TspSolution> strategies;
    strategies.add(0.10, &a);
    strategies.add(0.0, &b);  // share 0: not in the table
    strategies.add(0.05, &b);
    check(strategies.size() == 2, "a strategy with share 0 is left out");
    // Of the 0.85 the strategies leave, 0.6 is divided 1 : 1 : 0.5 between the small moves, `own`
    // and `rare`.
    const std::vector<optimaru::UseCaseMove<TspSolution>> moves = {{&own, 1.0}, {&rare, 0.5}};
    Table table(settings, strategies, moves, small);
    check(table.entries().size() == 6, "every single move is an entry of its own");
    auto s = shares(table);
    const double own_share = 0.85 * 0.6 * 1.0 / 2.5, rare_share = 0.85 * 0.6 * 0.5 / 2.5;
    const double small_share = 0.85 - own_share - rare_share;
    check(near(s["a"], 0.10) && near(s["b"], 0.05), "a strategy gets its weight of all steps");
    check(near(s["own"], own_share) && near(s["rare"], rare_share),
          "a use-case move gets its weight's part of the use-case share");
    check(near(s["relocate"], small_share * 0.75) && near(s["twoOpt"], small_share * 0.25),
          "the small moves divide the steps left by their weights");

    optimaru::StrategyShares<TspSolution> crowded;
    crowded.add(1.5, &a);
    crowded.add(0.5, &b);
    Table full(settings, crowded, moves, small);
    s = shares(full);
    check(full.entries().size() == 2 && near(s["a"], 0.75) && near(s["b"], 0.25),
          "strategies over 1 share every step by weight and leave none");

    // A weight that is not a number is refused, not left to spoil the draw.
    bool refused = false;
    try {
        optimaru::StrategyShares<TspSolution> bad;
        bad.add(std::nan(""), &a);
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    check(refused, "a weight that is not a finite number is refused");
    refused = false;
    try {
        optimaru::Solver<TspSolution> solver;
        solver.add_move_operator(std::make_unique<Named>("bad"), -1.0);
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    check(refused, "a use-case move with a negative weight is refused");
    auto refuses = [](optimaru::Settings checked) {
        try {
            optimaru::check_move_table(checked);
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    optimaru::Settings fine, nanWeight, hugeWeights, nanShare, nanAdaptation;
    nanWeight.strategies.descent_weight = std::nan("");
    hugeWeights.strategies.descent_weight = 1e308;
    hugeWeights.strategies.ruin_recreate_weight = 1e308;
    nanShare.custom_moves.share = std::nan("");
    nanAdaptation.move_selection.adaptation = std::nan("");
    check(!refuses(fine) && refuses(nanWeight) && refuses(hugeWeights) && refuses(nanShare) &&
                  refuses(nanAdaptation),
          "check_move_table refuses a NaN weight, an infinite total, a NaN share or adaptation");
    optimaru::Settings nanDescent, longDescent, wholeDescent;
    nanDescent.acceptance.closing_descent = std::nan("");
    longDescent.acceptance.closing_descent = 1.5;
    wholeDescent.acceptance.closing_descent = 1.0;
    check(refuses(nanDescent) && refuses(longDescent) && !refuses(wholeDescent),
          "check_move_table refuses a closing descent that is no part of the solve");
    optimaru::Settings infMove, hugeMoves;
    infMove.moves.swap_weight = INFINITY;
    hugeMoves.moves.relocate_weight = 1e308;
    hugeMoves.moves.two_opt_weight = 1e308;
    check(refuses(infMove) && refuses(hugeMoves),
          "check_move_table refuses a small move's infinite weight or an infinite total");

    // Nothing to choose between: no random number is used.
    const optimaru::StrategyShares<TspSolution> none;
    Table single(optimaru::Settings{}, none, {}, {{"relocate", 1.0}, {"twoOpt", 0.0}});
    std::mt19937_64 rng(3), untouched(3);
    check(single.entries().size() == 1 && single.draw(rng) == 0 && rng() == untouched(),
          "a table of one entry draws nothing");
    Table weightless(optimaru::Settings{}, none, {}, {{"relocate", 0.0}, {"twoOpt", 0.0}});
    check(weightless.entries().size() == 1 && weightless.entries()[0].kind == 0,
          "small moves without any weight leave the first kind, the sampler's fallback");

    // A small move the solution can never make has no share: one route has no tail swap, so a solve
    // with only that weight falls back to relocate. It is checked in full and repeats per seed.
    auto tailSwapOnly = [] {
        TspSolution s = buildTsp(1);
        optimaru::Settings config;
        config.moves.relocate_weight = 0.0;
        config.moves.list_swap_weight = 0.0;
        config.moves.two_opt_weight = 0.0;
        config.moves.tail_swap_weight = 1.0;
        config.perturbation.enabled = false;
        config.stop.time_limit = std::chrono::seconds(10);
        config.stop.step_limit = 3000;
        config.run.seed = 5;
        config.run.score_checks = optimaru::ScoreChecks::Full;
        TspCalculator calculator;
        TspSolution constructed = s;
        optimaru::Settings none = config;
        none.stop.step_limit = 1;
        const Score start = optimaru::Solver<TspSolution>(none).solve(constructed, calculator);
        const Score end = optimaru::Solver<TspSolution>(config).solve(s, calculator);
        return std::pair<Score, Score>{start, end};
    };
    const auto [fallbackStart, fallbackEnd] = tailSwapOnly();
    check(fallbackEnd >= fallbackStart && fallbackEnd == tailSwapOnly().second,
          "a small move the solution cannot make leaves relocate, the same for a seed");

    // A table that learns repeats for a seed: the work it learns from is counted, not timed.
    auto learningSolve = [] {
        TspSolution s = buildTsp(2);
        optimaru::Settings config;
        config.move_selection.adaptation = 2.0;
        config.stop.time_limit = std::chrono::seconds(10);
        config.stop.step_limit = 20000;
        config.run.seed = 11;
        TspCalculator calculator;
        const Score end = optimaru::Solver<TspSolution>(config).solve(s, calculator);
        return std::pair<Score, std::vector<std::vector<int>>>{end, s.routes};
    };
    check(learningSolve() == learningSolve(), "a solve with a learning table repeats for a seed");

    // Learning moves an entry's share by what it earns for its work, within the factor, and keeps
    // the configured shares while nothing gains.
    auto learned = [&](double adaptation) {
        optimaru::Settings adaptive;
        adaptive.move_selection.adaptation = adaptation;
        Table t(adaptive, none, {}, {{"relocate", 1.0}, {"twoOpt", 1.0}});
        std::mt19937_64 r(5);
        const Score low{0, -100.0}, high{0, -99.0};
        for (int i = 0; i < 20000; ++i) {
            const std::size_t e = t.draw(r);
            // relocate improves the current solution on every step, 2-opt never.
            t.learn(e, 2, low, low, low, e == 0 ? high : low);
        }
        return t.probability(0);
    };
    check(learned(1.0) == 0.5, "adaptation 1: the configured shares, whatever was earned");
    const double two = learned(2.0);
    // Not the full 0.8: the more of the work an entry does, the closer its rate is to the mean it
    // is compared with.
    check(two > 0.65 && two <= 0.8 && two == learned(2.0),
          "adaptation 2: the entry that earns is drawn more, within the factor, the same every "
          "run");
}

}  // namespace

int main() {
    testListVariable();
    testPinnedEntities();
    testRouletteWheelSelector();
    testCustomMoveProbability();
    testMoveExtension();
    testFailingCustomMoveCostsNoSteps();
    testOperatorPools();
    testPairedRuinRecreateMove();
    testMoveTable();
    testNearbyAndLnsOnRandomTsp();
    testNearbyListsOnALine();
    testExpandedMoves();
    std::printf("%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures,
                failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
