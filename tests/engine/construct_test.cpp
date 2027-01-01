// Tests of the constructions: first fit, constructions of a caller, the construction portfolio and
// parallel starts.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/construct/construction_extension.hpp"
#include "optimaru/utils/worker_threads.hpp"
#include "optimaru/utils/random.hpp"
#include "fixtures.hpp"

using namespace engine_test;

namespace {

// One hard point worse than the truth, so a start with this objective never reaches a feasible
// target.
class HandicappedCalculator final : public TaskAssignmentCalculator {
public:
    Score score() override {
        Score handicapped = TaskAssignmentCalculator::score();
        --handicapped.hard;
        return handicapped;
    }
};

void testMultiStartAndFfd(const Score& optimum) {
    std::printf("== assignment: multi-start + FFD ordering ==\n");
    {  // 4 SA threads on the conflicted instance; the best start must win.
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(10);
        config.stop.step_limit = 200000;
        config.run.parallel_starts = 4;
        config.acceptance.rule = optimaru::AcceptanceRule::SimulatedAnnealing;
        config.acceptance.start_temperature = {2, 50.0};
        optimaru::Solver<TaskAssignment> solver(config);
        Score result = solver.solve_multistart(
                s, [] { return std::make_unique<TaskAssignmentCalculator>(); });
        check(result == optimum && fullScore(s) == optimum, "multi-start (4 threads) optimum");
    }
    {  // A start that reaches the target ends the run. Only start 0 can; the others search with a
        // handicapped objective and would run out the 30 s.
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(30);
        config.stop.target_score = optimum;
        config.run.parallel_starts = 3;
        config.acceptance.rule = optimaru::AcceptanceRule::SimulatedAnnealing;
        config.acceptance.start_temperature = {2, 50.0};
        optimaru::Solver<TaskAssignment> solver(config);
        int made = 0;
        const auto start = std::chrono::steady_clock::now();
        const Score result =
                solver.solve_multistart(s, [&made]() -> std::unique_ptr<TaskAssignmentCalculator> {
                    if (made++ == 0) return std::make_unique<TaskAssignmentCalculator>();
                    return std::make_unique<HandicappedCalculator>();
                });
        const double seconds =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        check(seconds < 10.0, "multi-start: a start that reaches the target stops the others");
        check(result == optimum && fullScore(s) == optimum,
              "multi-start: the start that reached the target is the one returned");
    }
    {  // A start that throws (like a Python callback that raises): the siblings stop, and the
        // exception comes out of solve_multistart on the calling thread.
        TaskAssignment s = buildTaskInstance();
        const TaskAssignment before = s;
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(30);
        config.run.parallel_starts = 3;
        config.run.on_new_best = [](std::int64_t, const Score&) {
            throw std::runtime_error("boom");
        };
        optimaru::Solver<TaskAssignment> solver(config);
        const auto start = std::chrono::steady_clock::now();
        std::string caught;
        try {
            solver.solve_multistart(s, [] { return std::make_unique<TaskAssignmentCalculator>(); });
        } catch (const std::runtime_error& error) {
            caught = error.what();
        }
        const double seconds =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        check(caught == "boom", "multi-start rethrows a start's exception on the calling thread");
        check(seconds < 10.0, "the other starts stop once one fails (no 30 s wait)");
        check(s.assignment == before.assignment,
              "a failed multi-start leaves the solution as it was");
    }
    {  // A thread that cannot be created (injected before start 1): the start already running is
        // stopped and joined, and the error comes out of solve_multistart.
        TaskAssignment s = buildTaskInstance();
        const TaskAssignment before = s;
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(30);
        config.run.parallel_starts = 3;
        optimaru::Solver<TaskAssignment> solver(config);
        optimaru::worker_thread_start_hook = [](int index) {
            if (index == 1) {
                throw std::system_error(
                        std::make_error_code(std::errc::resource_unavailable_try_again),
                        "injected thread creation failure");
            }
        };
        const auto start = std::chrono::steady_clock::now();
        bool caught = false;
        try {
            solver.solve_multistart(s, [] { return std::make_unique<TaskAssignmentCalculator>(); });
        } catch (const std::system_error& error) {
            caught = std::string(error.what()).find("injected") != std::string::npos;
        }
        optimaru::worker_thread_start_hook = nullptr;
        const double seconds =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        check(caught, "multi-start rethrows a thread creation failure on the calling thread");
        check(seconds < 10.0, "the start already running is stopped and joined (no 30 s wait)");
        check(s.assignment == before.assignment,
              "a multi-start that could not start leaves the solution as it was");
    }
    {  // run_worker_threads itself: the failure on the very first thread, and
        // on a later one, with the workers that did start all joined.
        std::atomic<bool> stop{false};
        std::atomic<int> ran{0};
        optimaru::worker_thread_start_hook = [](int index) {
            if (index == 2)
                throw std::system_error(std::make_error_code(std::errc::not_enough_memory));
        };
        bool caught = false;
        try {
            optimaru::run_worker_threads(4, stop, [&stop, &ran](int) {
                while (!stop.load()) std::this_thread::yield();
                ++ran;
            });
        } catch (const std::system_error&) {
            caught = true;
        }
        check(caught && stop.load() && ran.load() == 2,
              "run_worker_threads: a failure at thread 2 sets stop, joins threads 0 and 1, "
              "rethrows");
        stop.store(false);
        optimaru::worker_thread_start_hook = [](int) {
            throw std::system_error(
                    std::make_error_code(std::errc::resource_unavailable_try_again));
        };
        caught = false;
        try {
            optimaru::run_worker_threads(3, stop, [](int) {});
        } catch (const std::system_error&) {
            caught = true;
        }
        check(caught && stop.load(), "run_worker_threads: a failure at thread 0 is rethrown too");
        optimaru::worker_thread_start_hook = nullptr;
        stop.store(false);
        std::vector<int> seen(5, 0);
        optimaru::run_worker_threads(5, stop,
                                     [&seen](int i) { seen[static_cast<std::size_t>(i)] = i + 1; });
        check(seen == std::vector<int>({1, 2, 3, 4, 5}) && !stop.load(),
              "run_worker_threads runs work(i) once per index and joins them all");
    }
    {  // request_stop() reaches every start.
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(30);
        config.run.parallel_starts = 3;
        optimaru::Solver<TaskAssignment> solver(config);
        solver.request_stop();
        const auto start = std::chrono::steady_clock::now();
        solver.solve_multistart(s, [] { return std::make_unique<TaskAssignmentCalculator>(); });
        const double seconds =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        check(seconds < 10.0, "request_stop() stops every multi-start start");
    }
    {  // First Fit Decreasing: initialize high-cost tasks first.
        TaskAssignment s = buildSeparableInstance();
        auto rowMax = [&s](int t) {
            return static_cast<double>(*std::max_element(s.cost[t].begin(), s.cost[t].end()));
        };
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(10);
        config.stop.step_limit = 50000;
        config.construction.difficulty = rowMax;
        TaskAssignmentCalculator calculator;
        Score result = optimaru::Solver<TaskAssignment>(config).solve(s, calculator);
        check(result == bruteForceOptimum(buildSeparableInstance()),
              "FFD entityDifficulty ordering");
    }
}

// A TSP whose traits name an unassigned pool: the last list. The traits specialization must be
// outside the anonymous namespace.
struct PooledTsp : TspSolution {};

}  // namespace

template <>
struct optimaru::SolutionTraits<PooledTsp> : optimaru::SolutionTraits<TspSolution> {
    static int unassigned_list(const PooledTsp& s) { return static_cast<int>(s.routes.size()) - 1; }
};

namespace {

class PooledTspCalculator final : public optimaru::Objective<PooledTsp> {
public:
    void rebuild(PooledTsp&) override {}
    Score score() override { return {0, 0.0}; }
};

// A repair that leaves everything to the engine's own, and notes the list that one keeps out of.
template <typename Solution>
struct GreedyAll final : optimaru::RepairOperator<Solution> {
    int excluded = -1;
    const char* name() const override { return "greedyAll"; }
    void recreate(optimaru::RepairContext<Solution>& ctx, std::vector<int> ruined,
                  std::mt19937_64& rng) override {
        excluded = ctx.greedy.excluded_list();
        ctx.greedy.recreate(ctx.editor, std::move(ruined), rng);
    }
};

// nothing_placed: what a use case asks before it sets what only suits a start from the
// construction.
void testNothingPlaced() {
    std::printf("== construction: nothing placed ==\n");
    TaskAssignment tasks = buildTaskInstance();
    check(optimaru::nothing_placed(tasks), "assignment shape: every entity without a value");
    tasks.assignment[2] = 0;
    check(!optimaru::nothing_placed(tasks), "one entity with a value: something is placed");

    PinnedTasks pinned{3, {1, -1, 2, -1}, {1, 0, 1, 0}};
    check(optimaru::nothing_placed(pinned), "pinned entities with their values do not count");
    pinned.assignment[1] = 0;
    check(!optimaru::nothing_placed(pinned), "a value on an entity that is not pinned does");

    TspSolution tour = buildRandomTsp(2, 10);
    check(optimaru::nothing_placed(tour), "sequence shape: every list empty");
    tour.routes[1].push_back(3);
    check(!optimaru::nothing_placed(tour), "one element in a list: something is placed");
}

// Solver::set_construction: a use case's own construction runs in place of the built-in one, once
// per solve and start.
void testCustomConstruction() {
    std::printf("== construction: a use case's own ==\n");
    std::atomic<int> calls{0};
    std::vector<std::uint64_t> seeds;
    std::mutex seeds_mutex;
    const auto mine = [&](optimaru::Editor<TaskAssignment>& editor,
                          const optimaru::ConstructionSettings&, std::uint64_t seed) {
        {
            std::lock_guard<std::mutex> lock(seeds_mutex);
            seeds.push_back(seed);
        }
        ++calls;
        // Places only what the caller left unplaced, as the contract asks.
        TaskAssignment& s = editor.solution();
        for (int t = 0; t < static_cast<int>(s.assignment.size()); ++t) {
            if (s.assignment[t] < 0) editor.assign(t, 0);
        }
    };
    {
        optimaru::Settings config;
        config.stop.step_limit = 1;
        TaskAssignment s = buildTaskInstance();
        optimaru::Solver<TaskAssignment> solver(config);
        solver.set_construction(mine);
        TaskAssignmentCalculator calculator;
        solver.solve(s, calculator);
        check(calls == 1, "it runs once per solve");
        int moved = 0;
        for (int v : s.assignment) moved += v != 0 ? 1 : 0;
        // One step is one move, which changes at most two tasks.
        check(moved <= 2, "the search starts from what it built (one step moves at most two)");
    }
    {  // A warm start keeps what the caller placed: the construction fills the rest.
        calls = 0;
        optimaru::Settings config;
        config.stop.step_limit = 1;
        config.moves.change_weight = 0.0;  // the one step swaps, so one task still holds 3
        TaskAssignment s = buildTaskInstance();
        s.assignment[1] = 3;
        optimaru::Solver<TaskAssignment> solver(config);
        solver.set_construction(mine);
        TaskAssignmentCalculator calculator;
        solver.solve(s, calculator);
        int threes = 0;
        for (int v : s.assignment) threes += v == 3 ? 1 : 0;
        check(calls == 1 && threes == 1, "a warm start keeps its placement");
    }
    {
        calls = 0;
        seeds.clear();
        optimaru::Settings config;
        config.stop.step_limit = 2000;
        config.run.seed = 40;
        config.run.parallel_starts = 3;
        TaskAssignment s = buildTaskInstance();
        optimaru::Solver<TaskAssignment> solver(config);
        solver.set_construction(mine);
        solver.solve_multistart(s, [] { return std::make_unique<TaskAssignmentCalculator>(); });
        check(calls == 3, "every start of a multi-start run uses it");
        std::sort(seeds.begin(), seeds.end());
        check(seeds == std::vector<std::uint64_t>{40, 41, 42}, "each with its start's seed");
    }
}

// The construction portfolio (construct/construction_extension.hpp): entry 0 is the use case's own
// (or the built-in) construction, a registered extension's are 1, 2, ... Off ignores them, Rotate
// spreads them over the starts, Best keeps the best of all. This is the cheapest worker per task,
// with one conflict left.
const std::vector<int> kCheapest = {1, 0, 2, 2, 1, 3};

// The best assignment by enumeration (4^6).
std::vector<int> bruteForceAssignment() {
    TaskAssignment s = buildTaskInstance();
    std::vector<int> best;
    Score bestScore{std::numeric_limits<std::int64_t>::min(), 0.0};
    for (int code = 0; code < 4096; ++code) {
        int c = code;
        for (int& v : s.assignment) {
            v = c % 4;
            c /= 4;
        }
        const Score score = fullScore(s);
        if (best.empty() || score > bestScore) {
            bestScore = score;
            best = s.assignment;
        }
    }
    return best;
}

std::mutex portfolioMutex;
std::vector<std::string> portfolioRuns;  // entry names, in the order they ran
std::atomic<int> portfolioExtensionCalls{0};
std::atomic<int> appendAllCalls{0};
std::atomic<std::size_t> appendAllGot{0};

optimaru::ConstructionFn<TaskAssignment> placing(std::string name, std::vector<int> values) {
    return [name, values](optimaru::Editor<TaskAssignment>& editor,
                          const optimaru::ConstructionSettings&, std::uint64_t) {
        {
            std::lock_guard<std::mutex> lock(portfolioMutex);
            portfolioRuns.push_back(name);
        }
        for (int t = 0; t < static_cast<int>(values.size()); ++t) {
            if (editor.solution().assignment[t] < 0) editor.assign(t, values[t]);
        }
    };
}

class TwoConstructions final : public optimaru::ConstructionExtension<TaskAssignment> {
public:
    void add_constructions(optimaru::ConstructionPortfolio<TaskAssignment>& portfolio,
                           const TaskAssignment&) override {
        ++portfolioExtensionCalls;
        portfolio.add("zero", placing("zero", std::vector<int>(6, 0)));
        portfolio.add("best", placing("best", bruteForceAssignment()));
    }
};

struct ClearConstructionExtensions {
    ~ClearConstructionExtensions() {
        optimaru::ConstructionExtensions<TaskAssignment>::clear();
        optimaru::ConstructionExtensions<TspSolution>::clear();
    }
};

void testConstructionPortfolio() {
    std::printf("== the construction portfolio ==\n");
    ClearConstructionExtensions clearAtEnd;
    optimaru::Settings config;
    config.stop.time_limit = std::chrono::minutes(1);
    config.stop.step_limit = 500;
    config.run.seed = 3;
    auto solveOnce = [](const optimaru::Settings& settings) {
        TaskAssignment s = buildTaskInstance();
        optimaru::Solver<TaskAssignment> solver(settings);
        TaskAssignmentCalculator calculator;
        const Score score = solver.solve(s, calculator);
        return std::make_pair(s.assignment, score);
    };
    const auto before = solveOnce(config);

    check(optimaru::ConstructionExtensions<TaskAssignment>::empty(),
          "nothing registered by default");
    check(optimaru::register_construction_extension<TwoConstructions>(), "register returns true");
    check(optimaru::ConstructionExtensions<TaskAssignment>::size() == 1, "... and registers once");

    // Off: the extension is not even asked.
    portfolioExtensionCalls = 0;
    portfolioRuns.clear();
    const auto off = solveOnce(config);
    check(off == before && portfolioExtensionCalls == 0 && portfolioRuns.empty(),
          "off: the same solve, the extension never asked");

    // Rotate with one start is entry 0: the same solve again.
    optimaru::Settings rotate = config;
    rotate.construction.portfolio = optimaru::ConstructionPortfolioMode::Rotate;
    portfolioRuns.clear();
    check(solveOnce(rotate) == before && portfolioRuns.empty(),
          "rotate, one start: entry 0, the same solve");

    // A time limit of 0 is construction only, and nothing cuts that short: as with Off.
    {
        optimaru::Settings none = config;
        none.stop.time_limit = std::chrono::milliseconds(0);
        const auto built = solveOnce(none);
        for (const auto mode : {optimaru::ConstructionPortfolioMode::Rotate,
                                optimaru::ConstructionPortfolioMode::Best}) {
            none.construction.portfolio = mode;
            check(solveOnce(none) == built, "time limit 0: entry 0 in full");
        }
    }

    // Rotate over 4 starts: builtin, zero, best, builtin.
    portfolioExtensionCalls = 0;
    portfolioRuns.clear();
    {
        optimaru::Settings multi = rotate;
        multi.run.parallel_starts = 4;
        TaskAssignment s = buildTaskInstance();
        optimaru::Solver<TaskAssignment> solver(multi);
        solver.solve_multistart(s, [] { return std::make_unique<TaskAssignmentCalculator>(); });
        std::sort(portfolioRuns.begin(), portfolioRuns.end());
        check(portfolioExtensionCalls == 4, "every start fills its own portfolio");
        check(portfolioRuns == std::vector<std::string>{"best", "zero"},
              "rotate: start i runs entry i mod n (starts 0 and 3 the built-in)");
    }

    // The order of the entries, through the public helper.
    {
        for (int start = 0; start < 3; ++start) {
            optimaru::Settings pick = rotate;
            pick.construction.start = start;
            TaskAssignment s = buildTaskInstance();
            TaskAssignmentCalculator calculator;
            optimaru::Editor<TaskAssignment> editor(s, calculator);
            optimaru::Neighborhoods none;
            portfolioRuns.clear();
            optimaru::run_construction_portfolio<TaskAssignment>(editor, pick, none, {}, false);
            const std::vector<std::string> expected[3] = {{}, {"zero"}, {"best"}};
            check(portfolioRuns == expected[start], "rotate entry " + std::to_string(start));
            bool complete = true;
            for (int v : s.assignment) complete = complete && v >= 0;
            check(complete, "... and every task placed");
        }
    }

    // Best keeps the best entry, on any start.
    {
        optimaru::Settings best = config;
        best.construction.portfolio = optimaru::ConstructionPortfolioMode::Best;
        for (int start = 0; start < 2; ++start) {
            best.construction.start = start;
            TaskAssignment s = buildTaskInstance();
            TaskAssignmentCalculator calculator;
            optimaru::Editor<TaskAssignment> editor(s, calculator);
            optimaru::Neighborhoods none;
            portfolioRuns.clear();
            optimaru::run_construction_portfolio<TaskAssignment>(editor, best, none, {}, false);
            check(portfolioRuns == std::vector<std::string>{"zero", "best"},
                  "best: every entry runs, in order");
            check(s.assignment == bruteForceAssignment() && editor.score() == fullScore(s),
                  "best: the best entry is kept, with its score");
        }
        // Ties keep the earlier entry: two assignments of the same score (0, -17).
        const std::vector<int> first = {1, 0, 1, 2, 1, 0};
        const std::vector<int> second = {1, 0, 2, 0, 1, 3};
        optimaru::ConstructionExtensions<TaskAssignment>::clear();
        struct Tie final : optimaru::ConstructionExtension<TaskAssignment> {
            void add_constructions(optimaru::ConstructionPortfolio<TaskAssignment>& portfolio,
                                   const TaskAssignment&) override {
                portfolio.add("second", placing("second", {1, 0, 2, 0, 1, 3}));
            }
        };
        optimaru::register_construction_extension<Tie>();
        TaskAssignment s = buildTaskInstance();
        TaskAssignmentCalculator calculator;
        optimaru::Editor<TaskAssignment> editor(s, calculator);
        optimaru::Neighborhoods none;
        portfolioRuns.clear();
        optimaru::run_construction_portfolio<TaskAssignment>(editor, best, none,
                                                             placing("first", first), false);
        TaskAssignment probe = buildTaskInstance();
        probe.assignment = second;
        check(portfolioRuns == std::vector<std::string>{"first", "second"} &&
                      s.assignment == first && editor.score() == fullScore(probe),
              "best: a tie keeps the earlier entry");
        optimaru::ConstructionExtensions<TaskAssignment>::clear();
        optimaru::register_construction_extension<TwoConstructions>();
    }

    // A built start: entry 0 is what it holds, the other entries start from it with everything
    // unplaced.
    {
        optimaru::Settings pick = rotate;
        pick.construction.start = 1;
        TaskAssignment s = buildTaskInstance();
        s.assignment = kCheapest;
        TaskAssignmentCalculator calculator;
        optimaru::Editor<TaskAssignment> editor(s, calculator);
        optimaru::Neighborhoods none;
        portfolioRuns.clear();
        optimaru::run_construction_portfolio<TaskAssignment>(editor, pick, none, {}, true);
        check(portfolioRuns == std::vector<std::string>{"zero"} &&
                      s.assignment == std::vector<int>(6, 0),
              "a built start: entry 1 rebuilds it from nothing placed");
        pick.construction.start = 0;
        s.assignment = kCheapest;
        TaskAssignmentCalculator again;
        optimaru::Editor<TaskAssignment> editor0(s, again);
        optimaru::run_construction_portfolio<TaskAssignment>(editor0, pick, none, {}, true);
        check(s.assignment == kCheapest, "a built start: entry 0 keeps it");
    }

    // A warm start runs no portfolio.
    {
        optimaru::Settings best = config;
        best.construction.portfolio = optimaru::ConstructionPortfolioMode::Best;
        best.stop.step_limit = 1;
        TaskAssignment s = buildTaskInstance();
        s.assignment[0] = 2;
        portfolioRuns.clear();
        portfolioExtensionCalls = 0;
        optimaru::Solver<TaskAssignment> solver(best);
        TaskAssignmentCalculator calculator;
        solver.solve(s, calculator);
        check(portfolioExtensionCalls == 0 && portfolioRuns.empty(), "a warm start: no portfolio");
    }

    // Cancellation: a stopped solve, or a spent budget, runs entry 0 only.
    {
        optimaru::Settings best = config;
        best.construction.portfolio = optimaru::ConstructionPortfolioMode::Best;
        TaskAssignment s = buildTaskInstance();
        optimaru::Solver<TaskAssignment> solver(best);
        solver.request_stop();
        TaskAssignmentCalculator calculator;
        portfolioRuns.clear();
        solver.solve(s, calculator);
        check(portfolioRuns.empty(), "a stopped solve skips every extension entry");

        best.construction.portfolio_seconds = 1e-9;
        TaskAssignment t = buildTaskInstance();
        TaskAssignmentCalculator calculator2;
        portfolioRuns.clear();
        optimaru::Solver<TaskAssignment>(best).solve(t, calculator2);
        check(portfolioRuns.empty(), "a spent budget skips the rest");

        // An entry that runs until it is told to stop returns within the budget; the entries after
        // it are skipped.
        optimaru::ConstructionExtensions<TaskAssignment>::clear();
        struct Slow final : optimaru::ConstructionExtension<TaskAssignment> {
            void add_constructions(optimaru::ConstructionPortfolio<TaskAssignment>& portfolio,
                                   const TaskAssignment&) override {
                portfolio.add("slow", [](optimaru::Editor<TaskAssignment>&,
                                         const optimaru::ConstructionSettings& cs, std::uint64_t) {
                    {
                        std::lock_guard<std::mutex> lock(portfolioMutex);
                        portfolioRuns.push_back("slow");
                    }
                    while (!(cs.stop_requested && cs.stop_requested())) {
                    }
                });
                portfolio.add("after", placing("after", std::vector<int>(6, 1)));
            }
        };
        optimaru::register_construction_extension<Slow>();
        best.construction.portfolio_seconds = 0.05;
        best.stop.step_limit = 1;
        TaskAssignment u = buildTaskInstance();
        TaskAssignmentCalculator calculator3;
        const auto began = std::chrono::steady_clock::now();
        optimaru::Solver<TaskAssignment>(best).solve(u, calculator3);
        const double took =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        bool complete = true;
        for (int v : u.assignment) complete = complete && v >= 0;
        check(portfolioRuns == std::vector<std::string>{"slow"} && took < 5.0 && complete,
              "a construction that heeds stop_requested ends the portfolio in time");
        optimaru::ConstructionExtensions<TaskAssignment>::clear();
    }

    // The budget never cuts entry 0, and the built-in construction places what an entry leaves out.
    {
        optimaru::Settings best = config;
        best.construction.portfolio = optimaru::ConstructionPortfolioMode::Best;
        best.construction.portfolio_seconds = 1e-9;  // spent before it starts
        TaskAssignment s = buildTaskInstance();
        TaskAssignmentCalculator calculator;
        optimaru::Editor<TaskAssignment> editor(s, calculator);
        optimaru::Neighborhoods none;
        bool toldToStop = true;
        const optimaru::ConstructionFn<TaskAssignment> half =
                [&](optimaru::Editor<TaskAssignment>& e, const optimaru::ConstructionSettings& cs,
                    std::uint64_t) {
                    toldToStop = cs.stop_requested && cs.stop_requested();
                    for (int t = 0; t < 3; ++t) e.assign(t, kCheapest[static_cast<std::size_t>(t)]);
                };
        optimaru::run_construction_portfolio<TaskAssignment>(editor, best, none, half, false);
        bool complete = true;
        for (int v : s.assignment) complete = complete && v >= 0;
        check(!toldToStop, "entry 0 is not told to stop by a spent budget");
        check(complete && editor.score() == fullScore(s),
              "what entry 0 left is placed by the built-in construction");
    }

    // The completion after an entry heeds the stop request and the time limit (not the budget), so
    // it does not scan every position for the rest of a large plan.
    {
        TspSolution big;
        std::mt19937_64 rng(5);
        for (int i = 0; i < 3000; ++i) {
            big.city.emplace_back(optimaru::random_real(rng, 0.0, 100.0),
                                  optimaru::random_real(rng, 0.0, 100.0));
        }
        big.routes.assign(2, {});
        const int n = static_cast<int>(big.city.size());
        struct One final : optimaru::ConstructionExtension<TspSolution> {
            void add_constructions(optimaru::ConstructionPortfolio<TspSolution>& portfolio,
                                   const TspSolution&) override {
                portfolio.add("one", [](optimaru::Editor<TspSolution>& e,
                                        const optimaru::ConstructionSettings&,
                                        std::uint64_t) { e.insert(0, 0, 0); });
            }
        };
        optimaru::ConstructionExtensions<TspSolution>::clear();
        optimaru::register_construction_extension<One>();
        const auto whole = [n](const TspSolution& t) {
            std::vector<int> all;
            for (const auto& route : t.routes) all.insert(all.end(), route.begin(), route.end());
            std::sort(all.begin(), all.end());
            bool ok = static_cast<int>(all.size()) == n;
            for (int i = 0; ok && i < n; ++i) ok = all[static_cast<std::size_t>(i)] == i;
            return ok;
        };
        const auto seconds = [](std::chrono::steady_clock::time_point since) {
            return std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count();
        };

        // Through the helper: entry 1 places one city, the solve is stopped 0.2 s in, and the rest
        // go without a scan.
        optimaru::Settings pick;
        pick.construction.portfolio = optimaru::ConstructionPortfolioMode::Rotate;
        pick.construction.start = 1;
        TspSolution t = big;
        TspCalculator calculator;
        optimaru::Editor<TspSolution> editor(t, calculator);
        optimaru::Neighborhoods none;
        auto began = std::chrono::steady_clock::now();
        const std::function<bool()> late = [&] { return seconds(began) > 0.2; };
        optimaru::run_construction_portfolio<TspSolution>(editor, pick, none, {}, false, late);
        const double helperTook = seconds(began);
        check(whole(t) && helperTook < 3.0, "a stopped completion places the rest at once (" +
                                                    std::to_string(helperTook) + " s)");

        // Through a solve with a short time limit, Rotate on start 1: the completion stops at the
        // limit.
        optimaru::Settings second = pick;
        second.stop.time_limit = std::chrono::milliseconds(300);
        second.stop.step_limit = 1;
        TspSolution r = big;
        TspCalculator calculator1;
        began = std::chrono::steady_clock::now();
        optimaru::Solver<TspSolution>(second).solve(r, calculator1);
        const double rotateTook = seconds(began);
        check(whole(r) && rotateTook < 3.3, "a completion through a solve ends near its limit (" +
                                                    std::to_string(rotateTook) + " s)");

        // With Best the built-in entry 0 stops at the limit and the entries after it are skipped.
        optimaru::Settings best;
        best.construction.portfolio = optimaru::ConstructionPortfolioMode::Best;
        best.construction.portfolio_seconds = 60.0;
        best.stop.time_limit = std::chrono::milliseconds(300);
        best.stop.step_limit = 1;
        TspSolution u = big;
        TspCalculator calculator2;
        began = std::chrono::steady_clock::now();
        optimaru::Solver<TspSolution>(best).solve(u, calculator2);
        const double solveTook = seconds(began);
        check(whole(u) && solveTook < 3.3,
              "a solve whose time runs out in entry 0 ends near its limit (" +
                      std::to_string(solveTook) + " s)");
        optimaru::ConstructionExtensions<TspSolution>::clear();
    }

    // The built-ins told to stop: after two scanned elements the rest go into the unassigned list
    // when the solve names one, or to the first value (assignment).
    {
        int asked = 0;
        optimaru::Settings withPool;
        withPool.unassigned_list = 1;
        optimaru::ConstructionSettings cs;
        cs.solve = &withPool;
        cs.stop_requested = [&asked] { return ++asked > 2; };
        TspSolution t = buildTsp(2);
        TspCalculator calculator;
        optimaru::Editor<TspSolution> editor(t, calculator);
        optimaru::cheapest_insertion(editor, cs);
        // (The two scanned elements may land in either list; the rest all in list 1.)
        check(t.routes[0].size() + t.routes[1].size() == t.city.size() &&
                      t.routes[1].size() >= t.city.size() - 2 &&
                      std::fabs(editor.score().soft + routeLength(t, t.routes[0]) +
                                routeLength(t, t.routes[1])) < 1e-9,
              "cheapest insertion told to stop parks the rest in the unassigned list");

        // The traits' pool comes first; without any pool the rest go to the lists in turn.
        asked = 0;
        PooledTsp pooled;
        pooled.city = buildTsp(1).city;
        pooled.routes.assign(3, {});
        PooledTspCalculator pooledCalculator;
        optimaru::Editor<PooledTsp> pooledEditor(pooled, pooledCalculator);
        optimaru::cheapest_insertion(pooledEditor, cs);  // cs names list 1; the traits list 2
        check(pooled.routes[2].size() >= pooled.city.size() - 2 &&
                      pooled.routes[0].size() + pooled.routes[1].size() + pooled.routes[2].size() ==
                              pooled.city.size(),
              "the traits' unassigned list takes the rest");
        asked = 0;
        optimaru::ConstructionSettings noPool;
        noPool.stop_requested = cs.stop_requested;
        TspSolution spread = buildTsp(3);
        TspCalculator spreadCalculator;
        optimaru::Editor<TspSolution> spreadEditor(spread, spreadCalculator);
        optimaru::cheapest_insertion(spreadEditor, noPool);
        std::vector<int> all;
        for (const auto& route : spread.routes) all.insert(all.end(), route.begin(), route.end());
        std::sort(all.begin(), all.end());
        bool once = all.size() == spread.city.size();
        for (std::size_t i = 0; once && i < all.size(); ++i) once = all[i] == static_cast<int>(i);
        check(once && spread.routes[0].size() >= 2 && spread.routes[1].size() >= 2 &&
                      spread.routes[2].size() >= 2,
              "without a pool the rest go to the lists in turn, each element once");

        asked = 0;
        TaskAssignment a = buildTaskInstance();
        TaskAssignmentCalculator taskCalculator;
        optimaru::Editor<TaskAssignment> taskEditor(a, taskCalculator);
        optimaru::first_fit(taskEditor, cs);
        bool restFirst = true;  // tasks 2.. (initialization order is the index order here)
        for (std::size_t t = 2; t < a.assignment.size(); ++t) restFirst &= a.assignment[t] == 0;
        check(a.assignment[0] >= 0 && a.assignment[1] >= 0 && restFirst &&
                      taskEditor.score() == fullScore(a),
              "first fit told to stop gives the rest the first value");
    }

    // A repair offered as a construction: it gets every element unplaced.
    {
        struct AppendAll final : optimaru::RepairOperator<TspSolution> {
            const char* name() const override { return "appendAll"; }
            void recreate(optimaru::RepairContext<TspSolution>& ctx, std::vector<int> ruined,
                          std::mt19937_64&) override {
                ++appendAllCalls;
                appendAllGot = ruined.size();
                for (int e : ruined) {
                    const int list = e % 2;
                    ctx.index.insert_at(
                            ctx.editor, list,
                            static_cast<int>(ctx.editor.solution()
                                                     .routes[static_cast<std::size_t>(list)]
                                                     .size()),
                            e);
                }
            }
        };
        struct Repairs final : optimaru::ConstructionExtension<TspSolution> {
            void add_constructions(optimaru::ConstructionPortfolio<TspSolution>& portfolio,
                                   const TspSolution&) override {
                portfolio.add_repair<AppendAll>("appendAll");
            }
        };
        optimaru::register_construction_extension<Repairs>();
        optimaru::Settings pick;
        pick.construction.portfolio = optimaru::ConstructionPortfolioMode::Rotate;
        pick.construction.start = 1;
        TspSolution s = buildTsp(2);
        TspCalculator calculator;
        optimaru::Editor<TspSolution> editor(s, calculator);
        optimaru::Neighborhoods none;
        optimaru::run_construction_portfolio<TspSolution>(editor, pick, none, {}, false);
        bool alternating = true;
        for (int l = 0; l < 2; ++l) {
            for (int e : s.routes[static_cast<std::size_t>(l)]) alternating &= e % 2 == l;
        }
        check(appendAllCalls == 1 && appendAllGot == s.city.size() && alternating,
              "a repair as a construction places every element");

        // And in a multi-start solve with full score checks.
        optimaru::Settings multi = pick;
        multi.construction.start = 0;
        multi.run.parallel_starts = 2;
        multi.stop.step_limit = 300;
        multi.run.score_checks = optimaru::ScoreChecks::Full;
        TspSolution t = buildTsp(2);
        optimaru::Solver<TspSolution> solver(multi);
        solver.solve_multistart(t, [] { return std::make_unique<TspCalculator>(); });
        check(appendAllCalls == 2, "... also as start 1 of a multi-start solve");
    }

    // The engine's own repair places nothing into the unassigned list, whether the traits or only
    // the settings name it.
    {
        // Every element on a route costs 1, one in the pool nothing, so the repair would rather use
        // the pool.
        struct RoutedCount final : optimaru::Objective<PooledTsp> {
            const PooledTsp* plan = nullptr;
            void rebuild(PooledTsp& p) override { plan = &p; }
            Score score() override {
                return {0, -static_cast<double>(plan->routes[0].size() + plan->routes[1].size())};
            }
        };
        PooledTsp pooled;
        pooled.city = buildTsp(1).city;
        pooled.routes.assign(3, {});
        pooled.routes[2] = {4};  // a caller's start that leaves one out
        RoutedCount calculator;
        optimaru::Editor<PooledTsp> editor(pooled, calculator);
        optimaru::ConstructionSettings cs;  // names no list: only the traits do
        GreedyAll<PooledTsp> repair;
        optimaru::ConstructionPortfolio<PooledTsp>::run_repair_as_construction(repair, editor, cs,
                                                                               1);
        check(repair.excluded == 2 && pooled.routes[2] == std::vector<int>{4} &&
                      pooled.routes[0].size() + pooled.routes[1].size() == pooled.city.size() - 1,
              "a repair as a construction places nothing into the pool the traits name");

        optimaru::Settings withPool;
        withPool.unassigned_list = 1;
        cs.solve = &withPool;
        TspSolution t = buildTsp(2);
        TspCalculator tspCalculator;
        optimaru::Editor<TspSolution> tspEditor(t, tspCalculator);
        GreedyAll<TspSolution> tspRepair;
        optimaru::ConstructionPortfolio<TspSolution>::run_repair_as_construction(tspRepair,
                                                                                 tspEditor, cs, 1);
        check(tspRepair.excluded == 1 && t.routes[1].empty() && t.routes[0].size() == t.city.size(),
              "... nor into the one the settings name");
    }
}

}  // namespace

int main() {
    const Score optimum = bruteForceOptimum(buildTaskInstance());
    testMultiStartAndFfd(optimum);
    testConstructionPortfolio();
    testNothingPlaced();
    testCustomConstruction();
    std::printf("%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures,
                failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
