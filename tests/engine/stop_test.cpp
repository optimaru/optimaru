// Tests of the stop rules: time and step limits, stalls, stop requests and stop criteria of a
// caller.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solver.hpp"
#include "fixtures.hpp"

using namespace engine_test;

namespace {

void testTerminations(const Score& optimum) {
    std::printf("== assignment: terminations ==\n");
    using Clock = std::chrono::steady_clock;

    {  // step_limit fires long before the 30s time_limit.
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(30);
        config.stop.step_limit = 1000;
        auto t0 = Clock::now();
        TaskAssignmentCalculator calculator;
        optimaru::Solver<TaskAssignment>(config).solve(s, calculator);
        double sec = std::chrono::duration<double>(Clock::now() - t0).count();
        check(sec < 5.0, "step_limit terminates early (" + std::to_string(sec) + "s)");
    }
    {  // target_score = optimum stops as soon as it is reached (SA is used
        // because it reliably reaches the conflicted instance's optimum).
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(30);
        config.stop.target_score = optimum;
        config.acceptance.rule = optimaru::AcceptanceRule::SimulatedAnnealing;
        config.acceptance.start_temperature = {2, 50.0};
        auto t0 = Clock::now();
        TaskAssignmentCalculator calculator;
        Score result = optimaru::Solver<TaskAssignment>(config).solve(s, calculator);
        double sec = std::chrono::duration<double>(Clock::now() - t0).count();
        check(result == optimum && sec < 5.0,
              "target_score terminates early (" + std::to_string(sec) + "s)");
    }
    {  // stall_time_limit: the toy optimum is found almost instantly, so
        // 200ms without improvement ends the solve well before 30s.
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(30);
        config.stop.stall_time_limit = std::chrono::milliseconds(200);
        auto t0 = Clock::now();
        TaskAssignmentCalculator calculator;
        optimaru::Solver<TaskAssignment>(config).solve(s, calculator);
        double sec = std::chrono::duration<double>(Clock::now() - t0).count();
        check(sec < 5.0, "stall_time_limit terminates early (" + std::to_string(sec) + "s)");
    }
    {  // The cooling gradient follows a step limit when it is further along
        // than the wall clock (simulated annealing on a step-limited run).
        optimaru::Limits termination;
        termination.time_limit = std::chrono::seconds(30);
        termination.step_limit = 1000;
        optimaru::StopCondition stepLimited(termination);
        stepLimited.should_stop(250, Score{0, 0.0}, /*forceTimeCheck=*/true);
        check(std::fabs(stepLimited.progress() - 0.25) < 0.01,
              "progress() = step fraction (0.25) on a step-limited run");
        termination.step_limit = 0;
        optimaru::StopCondition timeOnly(termination);
        timeOnly.should_stop(250, Score{0, 0.0}, /*forceTimeCheck=*/true);
        check(timeOnly.progress() < 0.01, "progress() = time fraction without a step limit");
    }
}

// The time limit counts from Limits::started_at when it is given, and a construction that runs out
// of time places the rest without a scan.
void testTimeLimitFromStartedAt() {
    std::printf("== stop: the time limit counts from started_at ==\n");
    using Clock = std::chrono::steady_clock;
    {
        optimaru::Limits limits;
        limits.time_limit = std::chrono::seconds(1);
        limits.started_at = Clock::now() - std::chrono::seconds(10);
        optimaru::StopCondition stop(limits);
        check(stop.should_stop(0, Score{0, 0.0}, /*forceTimeCheck=*/true),
              "a time limit spent before the engine started stops it at once");
        check(stop.progress() == 1.0, "progress() counts the time before the engine too");
    }
    {  // The stall limits count from the engine's start, where there is a start to improve on.
        optimaru::Limits limits;
        limits.time_limit = std::chrono::seconds(30);
        limits.stall_time_limit = std::chrono::seconds(5);
        limits.started_at = Clock::now() - std::chrono::seconds(10);
        optimaru::StopCondition stop(limits);
        check(!stop.should_stop(0, Score{0, 0.0}, /*forceTimeCheck=*/true),
              "the stall time limit does not count the time before the engine");
    }
    // Task 0 costs {7, 3, 9, 4}: the first-fit scan gives it value 1, a cut construction value 0.
    {
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(1);
        config.stop.started_at = Clock::now() - std::chrono::seconds(10);
        const auto t0 = Clock::now();
        TaskAssignmentCalculator calculator;
        optimaru::Solver<TaskAssignment>(config).solve(s, calculator);
        const double sec = std::chrono::duration<double>(Clock::now() - t0).count();
        bool allZero = true;
        for (int v : s.assignment) allZero = allZero && v == 0;
        check(allZero && sec < 1.0,
              "a construction past the time limit places the rest without a scan (" +
                      std::to_string(sec) + "s)");
    }
    {  // A time limit of 0 is construction only: the construction runs to the end.
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::milliseconds(0);
        config.stop.started_at = Clock::now() - std::chrono::seconds(10);
        TaskAssignmentCalculator calculator;
        optimaru::Solver<TaskAssignment>(config).solve(s, calculator);
        check(s.assignment[0] == 1, "a time limit of 0 keeps the whole construction");
    }
    {  // A use case's own construction is told to stop too, and the built-in one
        // places what it left.
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::milliseconds(300);
        int placed = 0;
        optimaru::Solver<TaskAssignment> solver(config);
        solver.set_construction([&placed](optimaru::Editor<TaskAssignment>& editor,
                                          const optimaru::ConstructionSettings& settings,
                                          std::uint64_t) {
            TaskAssignment& own = editor.solution();
            for (int t = 0; t < static_cast<int>(own.assignment.size()); ++t) {
                // A slow construction: 200 ms a task, asking between tasks.
                if (settings.stop_requested && settings.stop_requested()) return;
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                editor.assign(t, 3);
                ++placed;
            }
        });
        const auto t0 = Clock::now();
        TaskAssignmentCalculator calculator;
        solver.solve(s, calculator);
        const double sec = std::chrono::duration<double>(Clock::now() - t0).count();
        bool complete = true;
        for (int v : s.assignment) complete = complete && v >= 0;
        check(placed == 2 && complete && sec < 1.0,
              "an own construction stops at the time limit and the rest is placed (" +
                      std::to_string(placed) + " placed, " + std::to_string(sec) + "s)");
    }
}

// Solver::add_stop_criterion: asked once a step after the built-in limits, made fresh for every
// solve and every start.
void testCustomStopCriterion() {
    std::printf("== stop: a use case's own criterion ==\n");
    struct StopAtStep final : optimaru::StopCriterion {
        explicit StopAtStep(std::int64_t at, std::int64_t* last) : at_(at), last_(last) {}
        bool reached(const optimaru::StopState& state) override {
            *last_ = state.step;
            return state.step >= at_;
        }
        double progress(const optimaru::StopState& state) const override {
            return static_cast<double>(state.step) / static_cast<double>(at_);
        }
        std::int64_t at_;
        std::int64_t* last_;
    };
    std::int64_t last = -1;
    int made = 0;
    optimaru::Settings config;
    config.stop.time_limit = std::chrono::minutes(10);  // only the criterion binds
    TaskAssignment s = buildTaskInstance();
    optimaru::Solver<TaskAssignment> solver(config);
    solver.add_stop_criterion([&]() -> std::unique_ptr<optimaru::StopCriterion> {
        ++made;
        return std::make_unique<StopAtStep>(37, &last);
    });
    TaskAssignmentCalculator calculator;
    solver.solve(s, calculator);
    check(made == 1 && last == 37, "it stops the solve at the step it names");

    {  // The built-in limits are asked first: a step limit below it ends the solve.
        last = -1;
        optimaru::Settings limited = config;
        limited.stop.step_limit = 10;
        TaskAssignment t = buildTaskInstance();
        optimaru::Solver<TaskAssignment> first(limited);
        first.add_stop_criterion([&]() -> std::unique_ptr<optimaru::StopCriterion> {
            return std::make_unique<StopAtStep>(37, &last);
        });
        TaskAssignmentCalculator c;
        first.solve(t, c);
        check(last == 9, "after the built-in limits");
    }
    {  // progress() is the furthest criterion.
        std::int64_t unused = 0;
        optimaru::Limits limits;
        limits.time_limit = std::chrono::minutes(10);
        std::vector<std::unique_ptr<optimaru::StopCriterion>> custom;
        custom.push_back(std::make_unique<StopAtStep>(100, &unused));
        optimaru::StopCondition stop(limits, nullptr, nullptr, std::move(custom));
        stop.should_stop(25, Score{0, 0.0}, /*force_time_check=*/true);
        check(std::fabs(stop.progress() - 0.25) < 0.01, "its progress counts");
    }
    {  // Every start of a multi-start run gets its own, made on that start's
        // thread: the counter is atomic, as anything a factory shares must be.
        std::atomic<int> madeByStarts{0};
        optimaru::Settings multi = config;
        multi.run.parallel_starts = 3;
        TaskAssignment t = buildTaskInstance();
        optimaru::Solver<TaskAssignment> starts(multi);
        std::int64_t sink[3] = {0, 0, 0};
        std::atomic<int> next{0};
        starts.add_stop_criterion([&]() -> std::unique_ptr<optimaru::StopCriterion> {
            ++madeByStarts;
            return std::make_unique<StopAtStep>(50, &sink[next++ % 3]);
        });
        starts.solve_multistart(t, [] { return std::make_unique<TaskAssignmentCalculator>(); });
        check(madeByStarts.load() == 3, "every start of a multi-start run makes its own");
        check(sink[0] > 0 && sink[1] > 0 && sink[2] > 0, "and asks it");
    }
}

void testStallStepLimitAndRequestStop() {
    std::printf("== stall_step_limit, request_stop ==\n");
    using Clock = std::chrono::steady_clock;
    {  // stall_step_limit fires long before the 30s time_limit.
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(30);
        config.stop.stall_step_limit = 5000;
        auto t0 = Clock::now();
        TaskAssignmentCalculator calculator;
        optimaru::Solver<TaskAssignment>(config).solve(s, calculator);
        double sec = std::chrono::duration<double>(Clock::now() - t0).count();
        check(sec < 5.0, "stall_step_limit terminates early (" + std::to_string(sec) + "s)");
    }
    {  // request_stop() from another thread ends a running solve, which
        // hands back its best so far (the way to run a solve in the
        // background: a thread of the caller's own).
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(30);
        optimaru::Solver<TaskAssignment> solver(config);
        TaskAssignmentCalculator calculator;
        Score result;
        auto t0 = Clock::now();
        std::thread worker([&] { result = solver.solve(s, calculator); });
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        solver.request_stop();
        worker.join();
        double sec = std::chrono::duration<double>(Clock::now() - t0).count();
        check(sec < 5.0, "request_stop() from another thread ends a running solve (" +
                                 std::to_string(sec) + "s)");
        check(result == fullScore(s), "a stopped solve returns the score of the solution it left");
    }
}

}  // namespace

int main() {
    const Score optimum = bruteForceOptimum(buildTaskInstance());
    testTerminations(optimum);
    testTimeLimitFromStartedAt();
    testCustomStopCriterion();
    testStallStepLimitAndRequestStop();
    std::printf("%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures,
                failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
