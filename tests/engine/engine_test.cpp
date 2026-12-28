// Self-contained engine tests: every feature of the generic engine verified on
// two toy domains small enough to brute-force.
//   assignment shape — task assignment: cost matrix + conflicting task pairs.
//   sequence shape  — TSP: one (or more) cyclic routes over 2-D points.
// Also doubles as reference code for writing a SolutionTraits and an
// Objective against this engine.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/score/constraint/fairness.hpp"
#include "optimaru/score/hard_medium_soft_score.hpp"
#include "optimaru/score/levels.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/constraint/occupancy_grid.hpp"
#include "optimaru/score/constraint/run_rows.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/move/custom/move_extension.hpp"
#include "optimaru/move/move_table.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/construct/construction_extension.hpp"
#include "optimaru/solver_config.hpp"
#include "optimaru/utils/worker_threads.hpp"
#include "optimaru/testing/check.hpp"
#include "optimaru/utils/random.hpp"
#include "optimaru/utils/unique_ids.hpp"
#include "optimaru/testing/preview_parity.hpp"

using optimaru::Score;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

// ===========================================================================
// assignment shape: task assignment
// ===========================================================================
// Assign each task to a worker. Hard: -1 per conflicting task pair on the same
// worker. Soft: -cost[task][worker].
struct TaskAssignment {
    int workerCount = 0;
    std::vector<std::vector<long>> cost;         // [task][worker]
    std::vector<std::pair<int, int>> conflicts;  // task pairs
    std::vector<int> assignment;                 // decision variable; -1 = unassigned
};

// A solution type whose medium level folds into the engine's soft at 10^9
// (only its fold is used, in testAcceptanceConfig).
struct FoldedToy {};

}  // namespace

template <>
struct optimaru::MediumFoldOf<FoldedToy> {
    static constexpr optimaru::MediumFold value = optimaru::MediumFold::into_soft(1e9);
};

template <>
struct optimaru::SolutionTraits<TaskAssignment> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const TaskAssignment& s) {
        return static_cast<int>(s.assignment.size());
    }
    static int value_count(const TaskAssignment& s) { return s.workerCount; }
    static int value_of(const TaskAssignment& s, int e) { return s.assignment[e]; }
    static void assign(TaskAssignment& s, int e, int v) { s.assignment[e] = v; }
};

namespace {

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

// One hard point worse than the truth: a start that searches with this
// objective never reaches a feasible target.
class HandicappedCalculator final : public TaskAssignmentCalculator {
public:
    Score score() override {
        Score handicapped = TaskAssignmentCalculator::score();
        --handicapped.hard;
        return handicapped;
    }
};

// Deliberately wrong: forgets the conflict bookkeeping on insert. ScoreChecks::Full
// must catch this as score corruption.
class CorruptedCalculator final : public TaskAssignmentCalculator {
public:
    void after_assign(int t) override {
        int w = sched_->assignment[t];
        if (w >= 0) costSum_ += sched_->cost[t][w];  // conflicts "forgotten"
    }
};

// Conflicted instance: the 6-cycle of conflicts creates real local optima —
// used to test that SA / multi-start escape them.
TaskAssignment buildTaskInstance() {
    TaskAssignment s;
    s.workerCount = 4;
    s.cost = {
            {7, 3, 9, 4}, {2, 8, 5, 6}, {6, 4, 3, 8}, {5, 9, 2, 7}, {8, 2, 6, 3}, {4, 6, 7, 2},
    };
    s.conflicts = {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {0, 5}};
    s.assignment.assign(6, -1);
    return s;
}

// Separable instance (no conflicts): the landscape has no local optima, so
// EVERY acceptor must reach the exact optimum — this isolates acceptor
// correctness from search-hardness.
TaskAssignment buildSeparableInstance() {
    TaskAssignment s = buildTaskInstance();
    s.conflicts.clear();
    return s;
}

Score fullScore(const TaskAssignment& s) {
    long cost = 0;
    std::int64_t conflicts = 0;
    for (int t = 0; t < 6; ++t) cost += s.cost[t][s.assignment[t]];
    for (auto [a, b] : s.conflicts) {
        if (s.assignment[a] == s.assignment[b]) ++conflicts;
    }
    return {-conflicts, -static_cast<double>(cost)};
}

Score bruteForceOptimum(TaskAssignment s) {  // NOLINT: by-value scratch copy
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

void testAcceptors(const Score& separableOptimum, const Score& optimum) {
    std::printf("== assignment: acceptors ==\n");
    struct Case {
        optimaru::AcceptanceRule type;
        const char* name;
    };
    const Case cases[] = {
            {optimaru::AcceptanceRule::HillClimbing, "hill climbing"},
            {optimaru::AcceptanceRule::LateAcceptance, "late acceptance"},
            {optimaru::AcceptanceRule::EntityTabu, "entity tabu"},
            {optimaru::AcceptanceRule::SimulatedAnnealing, "simulated annealing"},
            {optimaru::AcceptanceRule::GreatDeluge, "great deluge"},
            {optimaru::AcceptanceRule::StepCountingHillClimbing, "step counting hill climbing"},
    };
    // On the separable (local-optimum-free) instance every acceptor must find
    // the exact optimum.
    for (const Case& c : cases) {
        TaskAssignment s = buildSeparableInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(10);
        config.stop.step_limit = 200000;
        config.acceptance.rule = c.type;
        config.acceptance.history_length = 50;
        config.acceptance.tabu_tenure = 3;
        config.acceptance.start_temperature = {2, 50.0};
        config.acceptance.water_level_step = {0, 0.01};
        config.acceptance.recount_interval = 50;
        config.run.seed = 7;
        optimaru::Solver<TaskAssignment> solver(config);
        TaskAssignmentCalculator calculator;
        Score result = solver.solve(s, calculator);
        check(result == separableOptimum && fullScore(s) == separableOptimum,
              std::string(c.name) + " reaches separable optimum");
    }
    // On the conflicted instance (real local optima) simulated annealing must
    // still reach the global optimum — it accepts worse moves while hot.
    {
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(10);
        config.stop.step_limit = 200000;
        config.acceptance.rule = optimaru::AcceptanceRule::SimulatedAnnealing;
        config.acceptance.start_temperature = {2, 50.0};
        config.run.seed = 7;
        TaskAssignmentCalculator calculator;
        Score result = optimaru::Solver<TaskAssignment>(config).solve(s, calculator);
        check(result == optimum && fullScore(s) == optimum,
              "simulated annealing escapes local optima (conflicted instance)");
    }
}

void testHistoryGrowth(const Score& separableOptimum) {
    std::printf("== late acceptance: history growth ==\n");
    // Stages restart the acceptor; whatever they do, the solve must return its
    // best solution with a consistent score, the same one for the same seed.
    // The step limit is the only binding criterion (the stages are timed on
    // the solve's progress, which a step limit drives), so the run is the
    // same on every machine.
    const auto run = [](bool kicks, optimaru::ScoreChecks checks, std::int64_t steps) {
        TaskAssignment s = buildSeparableInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::minutes(10);
        config.stop.step_limit = steps;
        config.acceptance.history_length = 1;
        config.acceptance.history_growth = 2.0;
        config.perturbation.enabled = kicks;
        config.perturbation.unimproved_step_trigger = 200;
        config.run.score_checks = checks;
        config.run.seed = 7;
        TaskAssignmentCalculator calculator;
        const Score result = optimaru::Solver<TaskAssignment>(config).solve(s, calculator);
        return std::make_pair(result, s.assignment);
    };
    for (bool kicks : {false, true}) {
        const auto [result, assignment] = run(kicks, optimaru::ScoreChecks::Off, 200000);
        TaskAssignment s = buildSeparableInstance();
        s.assignment = assignment;
        const std::string mode = kicks ? " (with kicks)" : " (no kicks)";
        check(result == separableOptimum && fullScore(s) == separableOptimum,
              "history growth reaches the separable optimum" + mode);
        check(run(kicks, optimaru::ScoreChecks::Off, 200000).second == assignment,
              "history growth is deterministic for a seed" + mode);
    }
    bool threw = false;
    try {
        run(true, optimaru::ScoreChecks::Full, 5000);
    } catch (const optimaru::ScoreMismatchError&) {
        threw = true;
    }
    check(!threw, "history growth passes ScoreChecks::Full");
}

// StallWatch on its own: a run is judged by its own best, and how long it is
// given.
void testStallWatch() {
    std::printf("== stalled: a run judged by its own best ==\n");
    constexpr std::int64_t kTrigger = 10;
    optimaru::StallWatch zero(0, 0, Score{0, 0.0});
    zero.on_kick();
    check(!zero.stalled(0), "a trigger of 0 still leaves steps between two kicks");
    optimaru::StallWatch never(std::numeric_limits<std::int64_t>::max(), 100, Score{0, 0.0});
    for (int i = 0; i < 5; ++i) never.on_kick();
    check(!never.stalled(0), "the largest trigger: never");
    const auto at = [](double soft) { return Score{0, soft}; };
    const auto idleSteps = [](optimaru::StallWatch& watch, const Score& score, int steps) {
        for (int i = 0; i < steps; ++i) watch.on_step(score);
    };
    optimaru::StallWatch watch(kTrigger, 0, at(-100.0));
    idleSteps(watch, at(-100.0), 9);
    check(!watch.stalled(0), "nine idle steps of ten: not stalled");
    idleSteps(watch, at(-100.0), 1);
    check(watch.stalled(0) && !watch.stalled(11), "ten: stalled, unless a stage asks for more");

    // A run that starts far below the best of the solve has time to climb: every
    // best of its own puts the stall off.
    watch.on_kick();  // the wait is 20 now
    watch.start_run(at(-500.0));
    idleSteps(watch, at(-500.0), 19);
    watch.on_step(at(-400.0));
    check(!watch.stalled(0), "a best of the run, still below the solve's: not stalled");
    // It took 20 steps to come, so eight times that is what the run is given.
    idleSteps(watch, at(-450.0), 159);
    check(!watch.stalled(0), "159 steps after a gap of 20: not stalled");
    idleSteps(watch, at(-450.0), 1);
    check(watch.stalled(0), "160: stalled");

    // The wait doubles with every kick up to kMaxWait triggers, and a new best
    // of the solve sets it back.
    optimaru::StallWatch waits(kTrigger, 0, at(0.0));
    const auto waitOf = [&](optimaru::StallWatch& watched) {
        watched.start_run(at(0.0));
        int steps = 0;
        while (!watched.stalled(0)) {
            watched.on_step(at(0.0));
            ++steps;
        }
        return steps;
    };
    const auto wait = [&] { return waitOf(waits); };
    check(wait() == 10, "the first wait is the trigger");
    waits.on_kick();
    check(wait() == 20, "a kick doubles it");
    for (int i = 0; i < 10; ++i) waits.on_kick();
    check(wait() == kTrigger * optimaru::StallWatch::kMaxWait, "up to kMaxWait triggers");
    optimaru::StallWatch large(kTrigger, 3, at(0.0));
    for (int i = 0; i < 20; ++i) large.on_kick();
    check(waitOf(large) == 3 * optimaru::StallWatch::kStepsPerItem,
          "or kStepsPerItem steps an entity, when that is more");
    waits.on_new_best();
    check(wait() == 10, "a new best of the solve sets it back");
    idleSteps(waits, at(0.0), 10);
    waits.wait_again();
    check(!waits.stalled(0), "wait_again: another wait, the same run");
}

// HistoryStages on its own: the lengths, when a stage is due, and the cap.
// Times are fractions of the solve.
void testHistoryStages() {
    std::printf("== late acceptance: the stages ==\n");
    const auto stagesOf = [](std::size_t history, double growth,
                             optimaru::AcceptanceRule rule =
                                     optimaru::AcceptanceRule::LateAcceptance,
                             bool customAcceptor = false) {
        optimaru::Settings config;
        config.acceptance.rule = rule;
        config.acceptance.history_length = history;
        config.acceptance.history_growth = growth;
        return optimaru::HistoryStages(config, customAcceptor, Score{0, -100.0}, 0.0);
    };
    check(stagesOf(400, 2.0).enabled(), "late acceptance with a factor above 1: on");
    check(!stagesOf(400, 1.0).enabled() && !stagesOf(400, 0.0).enabled(),
          "a factor of 1 or less: off");
    check(!stagesOf(400, 2.0, optimaru::AcceptanceRule::HillClimbing).enabled() &&
                  !stagesOf(400, 2.0, optimaru::AcceptanceRule::LateAcceptance, true).enabled(),
          "another rule or a custom acceptor: off");
    {
        // Without kicks a stage starts as soon as the search has converged
        // and the next one fits. The first stage (the configured history)
        // took 0.1, the second took 0.2, the third 0.4, and a fourth, taken
        // to cost 0.8, no longer fits after 0.7.
        optimaru::HistoryStages stages = stagesOf(400, 2.0);
        check(stages.min_patience() == 0, "before the first new best there is nothing to wait out");
        check(!stages.in_later_stage(), "the first stage is not a later one");
        stages.on_new_best(0.05);
        check(stages.min_patience() == 800, "after it, a stage is waited out for two histories");
        check(stages.on_converged(0.1, true), "no kicks: the second stage is due at convergence");
        stages.start_next(0.1);
        check(stages.history() == 800 && stages.min_patience() == 1600, "the history doubles");
        check(stages.in_later_stage(), "from the first restart on the search is in a later stage");
        check(stages.on_converged(0.3, true), "a third stage fits (0.3 + 0.4 <= 1)");
        stages.start_next(0.3);
        check(!stages.on_converged(0.7, true), "a fourth does not (0.7 + 0.8 > 1)");
        check(stages.history() == 1600 && stages.enabled(),
              "a stage that is not started leaves the history, and the stages stay on");
    }
    {
        // A stall before any new best ends the stages: the search began at a
        // local optimum, and the start's score is where it stands.
        optimaru::HistoryStages warm = stagesOf(400, 2.0);
        check(!warm.on_converged(0.1, true) && !warm.enabled(),
              "a stall with nothing better than the start found: no stage, and none later");
        warm.on_new_best(0.2);
        check(!warm.enabled(), "a new best after that does not bring them back");
    }
    {
        // With kicks a stage waits until no new best has come for four times
        // as long as it would take.
        optimaru::HistoryStages stages = stagesOf(400, 2.0);
        stages.on_new_best(0.05);
        check(!stages.on_converged(0.05, false), "kicks on: not due right after a new best");
        check(!stages.on_converged(0.44, false) && stages.on_converged(0.46, false),
              "due once the stall is four times the next stage's cost (0.4 of 0.1)");
    }
    {
        // A factor close to 1 still lengthens a short history, and the cap
        // holds: at it a stage restarts with the same length, at the same
        // cost.
        optimaru::HistoryStages slow = stagesOf(1, 1.2);
        slow.on_new_best(0.005);
        slow.on_converged(0.01, true);
        slow.start_next(0.01);
        check(slow.history() == 2, "a factor of 1.2 takes a one-entry history to two");

        const std::size_t cap = optimaru::HistoryStages::kMaxHistory;
        optimaru::HistoryStages capped = stagesOf(cap - 1, 2.0);
        capped.on_new_best(0.05);
        capped.on_converged(0.1, true);
        capped.start_next(0.1);  // (the acceptor it returns, 16 MB at the cap, is not needed here)
        check(capped.history() == cap, "the history stops at the cap");
        // That stage took 0.4. One of the same cost fits after 0.5; a doubled
        // one (0.8) would not.
        check(capped.on_converged(0.5, true),
              "at the cap the next stage costs what the last did (0.5 + 0.4 <= 1)");
        capped.start_next(0.5);
        check(capped.history() == cap, "and has the same length");
        check(!capped.on_converged(0.9, true), "which no longer fits after 0.9");
        check(stagesOf(cap * 4, 2.0).history() == cap, "a configured history above the cap is cut");
    }
}

// A search that starts at a local optimum, as a warm start from a solved
// solution does. A stage restarts from the start's score, which is where the
// search stands, so it loosens nothing; before the stages ended themselves
// here, each stall took one in the place of the kick, and a solve with a
// budget for many stages returned its start.
void testHistoryGrowthOnAWarmStart(const Score& optimum) {
    std::printf("== late acceptance: history growth on a warm start ==\n");
    // Late acceptance alone stops short of the optimum of the conflicted
    // instance: that is the start.
    TaskAssignment stuck = buildTaskInstance();
    {
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::minutes(10);
        config.stop.step_limit = 20000;
        config.acceptance.history_length = 50;
        config.perturbation.enabled = false;
        config.run.seed = 7;
        TaskAssignmentCalculator calculator;
        const Score local = optimaru::Solver<TaskAssignment>(config).solve(stuck, calculator);
        check(local < optimum, "late acceptance alone stops below the optimum: the warm start");
    }
    const auto run = [&stuck](double growth, std::uint64_t seed) {
        TaskAssignment s = stuck;
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::minutes(10);
        config.stop.step_limit = 100000;
        config.acceptance.history_length = 50;
        config.acceptance.history_growth = growth;
        config.perturbation.enabled = true;
        config.perturbation.unimproved_step_trigger = 200;
        config.perturbation.min_ruin_fraction = 0.34;
        config.perturbation.max_ruin_fraction = 0.67;
        config.run.seed = seed;
        TaskAssignmentCalculator calculator;
        const Score result = optimaru::Solver<TaskAssignment>(config).solve(s, calculator);
        return std::make_pair(result, s.assignment);
    };
    // Over ten seeds, as in testLnsEscapesLocalOptimum: a single seed reaching
    // the optimum is a coin toss.
    int plainReached = 0, stagedReached = 0;
    bool sameSteps = true;
    for (std::uint64_t seed = 0; seed < 10; ++seed) {
        const auto plain = run(0.0, seed);
        const auto staged = run(2.0, seed);
        if (plain.first == optimum) ++plainReached;
        if (staged.first == optimum) ++stagedReached;
        sameSteps = sameSteps && staged.second == plain.second;
    }
    std::printf("    the optimum on %d of 10 seeds, %d with history growth\n", plainReached,
                stagedReached);
    check(plainReached >= 3, "from the warm start, the kicks reach the optimum");
    check(stagedReached >= 3, "with history growth they still do");
    check(sameSteps, "and step for step: the same assignment as without history growth");
}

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

// The time limit counts from Limits::started_at when the caller gives one
// (the Python solve() gives the moment it was called), and a construction
// that the time limit overtakes stops scanning and places the rest at once.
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
    // Task 0 costs {7, 3, 9, 4}: the first-fit scan gives it value 1, a cut
    // construction value 0 without a scan.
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

void testEnvironmentMode() {
    std::printf("== assignment: ScoreChecks::Full score-corruption detection ==\n");
    {  // A correct calculator survives ScoreChecks::Full.
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(10);
        config.stop.step_limit = 2000;
        config.run.score_checks = optimaru::ScoreChecks::Full;
        TaskAssignmentCalculator calculator;
        bool threw = false;
        try {
            optimaru::Solver<TaskAssignment>(config).solve(s, calculator);
        } catch (const optimaru::ScoreMismatchError&) {
            threw = true;
        }
        check(!threw, "correct objective passes ScoreChecks::Full");
    }
    {  // A buggy calculator is caught.
        TaskAssignment s = buildTaskInstance();
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::seconds(10);
        config.stop.step_limit = 2000;
        config.run.score_checks = optimaru::ScoreChecks::Full;
        CorruptedCalculator calculator;
        bool threw = false;
        try {
            optimaru::Solver<TaskAssignment>(config).solve(s, calculator);
        } catch (const optimaru::ScoreMismatchError&) {
            threw = true;
        }
        check(threw, "corrupted objective throws ScoreMismatchError");
    }
}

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
    {  // A start that reaches the target ends the run. Start 0 can reach the
        // optimum; starts 1 and 2 search with a handicapped objective and
        // never do, so on their own they would run out the 30 s. Their scores
        // are on the handicapped scale, always below start 0's, so start 0
        // is also the one the comparison picks.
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
    {  // A start that throws (here: a raising on_new_best, as a Python callback
        // that raises does): caught on its thread, the siblings stop, and the
        // exception comes out of solve_multistart on the calling thread
        // instead of std::terminate.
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
    {  // A thread that cannot be created (std::system_error, here injected
        // through the test seam before start 1): the start already running
        // is stopped and joined, and the error comes out of solve_multistart
        // instead of std::terminate (a joinable std::thread destroyed).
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

}  // namespace

// ===========================================================================
// sequence shape: TSP (cyclic routes over 2-D points)
// ===========================================================================
namespace {

struct TspSolution {
    std::vector<std::pair<double, double>> city;  // coordinates per element id
    std::vector<std::vector<int>> routes;         // the list decision variable
};

}  // namespace

template <>
struct optimaru::SolutionTraits<TspSolution> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;
    static int list_count(const TspSolution& s) { return static_cast<int>(s.routes.size()); }
    static int element_count(const TspSolution& s) { return static_cast<int>(s.city.size()); }
    static int list_size(const TspSolution& s, int l) {
        return static_cast<int>(s.routes[l].size());
    }
    static int element_at(const TspSolution& s, int l, int p) { return s.routes[l][p]; }
    static void insert_element(TspSolution& s, int l, int p, int e) {
        s.routes[l].insert(s.routes[l].begin() + p, e);
    }
    static int remove_element(TspSolution& s, int l, int p) {
        int e = s.routes[l][p];
        s.routes[l].erase(s.routes[l].begin() + p);
        return e;
    }
    static void reverse_segment(TspSolution& s, int l, int first, int last) {
        std::reverse(s.routes[l].begin() + first, s.routes[l].begin() + last + 1);
    }
};

namespace {

double dist(const TspSolution& s, int a, int b) {
    double dx = s.city[a].first - s.city[b].first;
    double dy = s.city[a].second - s.city[b].second;
    return std::sqrt(dx * dx + dy * dy);
}

double routeLength(const TspSolution& s, const std::vector<int>& route) {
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

// A TSP whose traits name an unassigned pool: the last list. (The traits
// specialization must sit outside the anonymous namespace, hence the break.)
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

TspSolution buildTsp(int routeCount) {
    TspSolution s;
    s.city = {{0, 0}, {10, 1}, {9, 8}, {2, 9}, {5, 5}, {12, 6}, {1, 4}, {7, 12}};
    s.routes.assign(routeCount, {});
    return s;
}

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

}  // namespace

// ===========================================================================
// Performance features: adaptive operator selection, LNS, nearby selection
// ===========================================================================
namespace {

// A task assignment with pins. Each task costs its worker's index, so every
// pinned task on a high worker is a move away from a better score.
struct PinnedTasks {
    int workerCount = 0;
    std::vector<int> assignment;
    std::vector<char> pinned;
};

}  // namespace

template <>
struct optimaru::SolutionTraits<PinnedTasks> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const PinnedTasks& s) { return static_cast<int>(s.assignment.size()); }
    static int value_count(const PinnedTasks& s) { return s.workerCount; }
    static int value_of(const PinnedTasks& s, int e) { return s.assignment[e]; }
    static void assign(PinnedTasks& s, int e, int v) { s.assignment[e] = v; }
    static bool is_pinned(const PinnedTasks& s, int e) { return s.pinned[e] != 0; }
};

namespace {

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

// A caller's operator, as a domain would write one. `calls` shows whether the
// engine gave it a turn.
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

    // Off the calling thread an escaping exception would end the process, so
    // a multi-start must refuse before it starts one.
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

// A build's move extension (move/custom/move_extension.hpp): every engine of the
// solution type adds its moves once, before its first solve, also each start
// of a multi-start run; with none registered the search is what it was.
std::atomic<int> extensionCalls{0};
thread_local int extensionMoveCallsHere = 0;

// The registration form docs/extending.md gives a build's header: an inline
// variable at namespace scope, initialized while the program loads (main checks).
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

    // An extension that adds nothing leaves the search as it was: the call
    // itself draws nothing and changes no move table.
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

void testLnsEscapesLocalOptimum(const Score& optimum) {
    std::printf("== LNS: ruin & recreate escapes local optima ==\n");
    // Hill climbing alone gets permanently stuck on the conflicted instance
    // (shown in the acceptor tests); with LNS kicks it must reach the optimum.
    optimaru::Settings config;
    // The step limit must be the ONLY binding criterion: with a 10s wall-clock
    // limit next to it, a slow runner stops at whatever step it happens to
    // reach, so the same seed explores a different amount of search on every
    // machine. That is how a real regression in the ruin order passed CI while
    // failing locally 3/3 — the check could not do its job. The budget below
    // is far above the ~0.1s these 100000 steps take; it exists only so the
    // run cannot hang forever.
    config.stop.time_limit = std::chrono::minutes(10);
    config.stop.step_limit = 100000;
    config.acceptance.rule = optimaru::AcceptanceRule::HillClimbing;
    config.perturbation.enabled = true;
    config.perturbation.unimproved_step_trigger = 200;
    // 6 entities: ruin 2-4 of them per kick (the default 10-30% would remove
    // just one, too weak to escape the conflict cycle's local optimum).
    config.perturbation.min_ruin_fraction = 0.34;
    config.perturbation.max_ruin_fraction = 0.67;
    // Over ten seeds, not one: whether a given seed's kicks land on the
    // optimum within the budget is a coin toss (about half of them do), so a
    // single seed checks the draws of the day more than the kicks. Hill
    // climbing alone reaches it on none (the acceptor tests).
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

    // The same under ScoreChecks::Full: ruin (unassign) and greedy recreate must
    // keep the incremental score consistent at every step.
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

    // How many a kick ruins: the drawn share, at most n - 1 and the maximum,
    // and never none.
    check(optimaru::kick_ruin_count(7, 10, 60) == 7, "a kick ruins the share it drew");
    check(optimaru::kick_ruin_count(20, 10, 60) == 9, "at most all but one");
    check(optimaru::kick_ruin_count(50, 100, 30) == 30, "at most the configured maximum");
    check(optimaru::kick_ruin_count(0, 10, 60) == 1, "at least one");
    check(optimaru::kick_ruin_count(0, 1, 60) == 1 && optimaru::kick_ruin_count(5, 1, 60) == 1,
          "one of a single entity or element");
    check(optimaru::kick_ruin_count(3, 10, 0) == 1 && optimaru::kick_ruin_count(3, 10, -4) == 1,
          "one with a maximum below one");

    // The destroy-repair move and the iterated local search: no maximum of
    // their own, the same bounds, and exactly the clamp they inlined before.
    check(optimaru::clamp_ruin_count(7, 10) == 7, "a ruin removes the count it drew");
    check(optimaru::clamp_ruin_count(20, 10) == 9 && optimaru::clamp_ruin_count(0, 10) == 1,
          "at most all but one, at least one");
    check(optimaru::clamp_ruin_count(0, 1) == 1 && optimaru::clamp_ruin_count(5, 1) == 1,
          "one of a single entity or element");
    for (int n = 2; n <= 40; ++n)
        for (int drawn = -3; drawn <= 50; ++drawn)
            check(optimaru::clamp_ruin_count(drawn, n) == std::clamp(drawn, 1, n - 1),
                  "clamp_ruin_count matches the inline clamp for n >= 2");

    // One entity, end to end, with the settings above (hill climbing, a kick
    // every 50 unimproved steps, ScoreChecks::Full): the kicks neither crash
    // nor corrupt the score. That they ruin one is what the checks above say.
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

// 100 uniform-random cities (fixed instance seed): the standard benchmark
// shape for nearby selection + LNS. Verified over a 5-seed sweep: the boosted
// solver beats plain local search on every seed, even when the boosted run
// gets only HALF the outer steps (its LNS polish moves are extra evaluations,
// so halving the outer budget makes the total evaluation counts comparable).
TspSolution buildRandomTsp(int routeCount, int cityCount) {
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

// Solver::add_stop_criterion: a stop rule of the use case's own, asked once a
// step after the built-in limits, made fresh for every solve and every start.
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

// nothing_placed: what a use case asks before it sets what only suits a
// start from the construction.
// The portable draws give these numbers for seed 42 on every platform: CI runs
// this on Linux (libstdc++) and macOS (libc++), so a change to a primitive, or
// a platform that draws differently, fails here before it moves any result.
void testPortableDraws() {
    std::printf("== utils/random.hpp: portable draws ==\n");
    std::mt19937_64 rng(42);
    std::vector<int> indices;
    for (int i = 0; i < 4; ++i) indices.push_back(optimaru::random_index(rng, 1000));
    check(indices == std::vector<int>{406, 824, 450, 662}, "random_index");
    const double u1 = optimaru::random_unit(rng);
    const double u2 = optimaru::random_unit(rng);
    check(u1 == 0.90326896642837828 && u2 == 0.094068311762837031, "random_unit");
    std::vector<int> shuffled{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    optimaru::random_shuffle(shuffled.begin(), shuffled.end(), rng);
    check(shuffled == std::vector<int>{7, 4, 5, 0, 2, 1, 3, 8, 9, 6}, "random_shuffle");
    check(optimaru::random_int(rng, -5, 5) == -3, "random_int");
    check(!optimaru::random_bool(rng, 0.5), "random_bool");
    check(optimaru::random_index(rng, 0) == 0, "random_index of an empty range is 0");
}

// The message is what the Python tests and the guides quote.
void testUniqueIds() {
    std::printf("== utils/unique_ids.hpp: one id per item ==\n");
    struct Named {
        std::string id;
        std::string code;
    };
    const std::vector<Named> items{{"a", "x"}, {"b", "x"}, {"a", "y"}};
    auto message = [](auto&& call) {
        try {
            call();
        } catch (const std::invalid_argument& error) {
            return std::string(error.what());
        }
        return std::string();
    };
    check(message([&] { optimaru::require_unique_ids(items, "shift"); }) ==
                  "shift id 'a' is used more than once: every shift needs its own id",
          "an id used twice is refused by name");
    check(message([&] { optimaru::require_unique_keys(items, &Named::code, "talk", "code"); }) ==
                  "talk code 'x' is used more than once: every talk needs its own code",
          "another member can be the key");
    const std::vector<Named> distinct{{"a", "x"}, {"b", "y"}};
    check(message([&] { optimaru::require_unique_ids(distinct, "shift"); }).empty() &&
                  message([&] {
                      optimaru::require_unique_ids(std::vector<Named>{}, "shift");
                  }).empty(),
          "distinct ids and an empty list pass");

    // A key that is a whole number is written between the same quotes.
    struct Numbered {
        std::int64_t id;
        int lane;
    };
    const std::vector<Numbered> numbered{{7, 1}, {-3, 2}, {7, 2}};
    check(message([&] { optimaru::require_unique_ids(numbered, "team assignment"); }) ==
                  "team assignment id '7' is used more than once: every team assignment needs "
                  "its own id",
          "a whole-number id used twice is refused by name");
    check(message([&] {
              optimaru::require_unique_keys(numbered, &Numbered::lane, "slot", "lane");
          }) == "slot lane '2' is used more than once: every slot needs its own lane",
          "another whole-number member can be the key");
    const std::vector<Numbered> apart{{0, 1}, {-1, 2}, {1, 3}};
    check(message([&] { optimaru::require_unique_ids(apart, "team assignment"); }).empty() &&
                  message([&] {
                      optimaru::require_unique_ids(std::vector<Numbered>{}, "team assignment");
                  }).empty(),
          "distinct whole-number ids and an empty list pass");
}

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

// Solver::set_construction: a use case's own construction runs in place of the
// built-in one, once per solve, before the search, and every start of a
// multi-start run uses it.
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
        // One step is one move of the mix (a kick needs a stall first), and a
        // move changes at most two tasks.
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

    // Consistency: 2 routes with nearby + LNS under ScoreChecks::Full, plus element
    // conservation (ruin/recreate must not lose or duplicate visits).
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

}  // namespace

// ===========================================================================
// Engine breadth: expanded moves, limits
// ===========================================================================
namespace {

// NeighborSettings::position: the lists of the distance |a - b|, equal ones by index, as build()
// makes them from every pair.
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

void testScoresAgree() {
    std::printf("== ScoreChecks: what counts as the same soft score ==\n");
    using optimaru::scores_agree;
    // Box sizing's soft score of -1873706508.692967 against its recompute's
    // -...969: a few units in the last place, which the absolute bound of 1e-6
    // alone called corruption.
    check(scores_agree({-1, -1873706508.692967}, {-1, -1873706508.692969}),
          "a few units in the last place of a large soft score agree");
    check(!scores_agree({-1, -1873706508.0}, {-1, -1873706508.01}),
          "a difference of 0.01 at that size does not");
    check(scores_agree({0, -12.0000004}, {0, -12.0}), "small scores: within 1e-6 agree");
    check(!scores_agree({0, -12.00001}, {0, -12.0}), "small scores: 1e-5 does not");
    check(!scores_agree({1, -12.0}, {0, -12.0}), "hard levels must be equal");
    // +200.1 and -200.1 medium, folded by 1e9, next to a total of 0.
    check(scores_agree({0, 0.000057}, {0, 0.0}, 400.2e9),
          "a residue of large contributions that cancel agrees");
    check(!scores_agree({0, 1.0}, {0, 0.0}, 400.2e9), "a soft unit next to them does not");

    using optimaru::improves;
    check(!improves({0, -69260.76 + 1.5e-11}, {0, -69260.76}), "rounding noise is no improvement");
    check(!improves({0, -12.0}, {0, -12.0}) && !improves({0, -13.0}, {0, -12.0}),
          "neither is the same or a worse score");
    check(improves({0, -69260.76 + 1e-6}, {0, -69260.76}), "a gain of 1e-6 is");
    check(!improves({0, -1.0e13 + 0.01}, {0, -1.0e13}) &&
                  improves({0, -1.0e13 + 1.0}, {0, -1.0e13}),
          "one soft unit is an improvement below a medium level packed into 1e13, its noise is "
          "not");
    check(improves({1, -50.0}, {0, -12.0}) && !improves({0, -12.0}, {1, -50.0}),
          "a better hard level improves whatever the soft score");
}

void testFailingCustomMoveCostsNoSteps() {
    std::printf("== Local search: a custom move that finds nothing ==\n");
    // A step on which the use case's move finds nothing (apply() returns
    // false) goes to the move mix instead. Before, the step was lost, and the
    // selector, hearing nothing, kept drawing the operator on nearly every
    // step: the 100-city tour never got shorter than its construction. With
    // an operator that always fails it must improve at least half as much as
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

// In stages the share of custom operators can be narrower from the first
// restart on (AcceptanceSettings::later_stage_custom_move_share). With a
// one-entry history on the 100-city tour the first stage is over within a
// fraction of the run, so most of it is later stages. The counting operator
// makes no move, so its share is 0.1: the search has to get on at nearly its
// own pace for the stages to fit in the steps. The selector takes turns
// evenly (Uniform), so the draws measure the share alone: an adaptive one
// would hear every failed draw as a rejection and draw the operator less.
void testCustomMoveShareInLaterStages() {
    std::printf("== late acceptance: the custom move share in later stages ==\n");
    auto staged = [](double share) {
        TspSolution s = buildRandomTsp(1, 100);
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::minutes(10);  // the step limit binds
        config.stop.step_limit = 600000;
        config.run.seed = 11;
        config.custom_moves.share = 0.1;
        config.acceptance.history_length = 1;
        config.acceptance.history_growth = 2.0;
        config.acceptance.later_stage_custom_move_share = share;
        config.ruin_recreate.selection_type = optimaru::SelectionScheme::Uniform;
        int calls = 0;
        optimaru::Solver<TspSolution> solver(config);
        solver.add_move_operator(std::make_unique<CountingMove<TspSolution>>(calls));
        TspCalculator calculator;
        solver.solve(s, calculator);
        return calls;
    };
    const int whole = staged(1.0);
    const int tenth = staged(0.1);
    const int firstOnly = staged(0.0);
    std::printf("    custom operator draws in 600000 steps: share 1 %d, share 0.1 %d, share 0 %d\n",
                whole, tenth, firstOnly);
    check(firstOnly > 0 && firstOnly < whole / 2,
          "a later-stage share of 0: the operator is drawn in the first stage only");
    check(tenth > firstOnly && tenth < whole / 2, "a share of 0.1: drawn far less in later stages");
}

// Kicks on tours, half of them from the best tour: going back to it writes past
// the hooks that keep the element index, so the index is built again. A stale one
// would have the ruins and moves after it edit the wrong places.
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

// The stages at work. With a history of one entry and no kicks, late
// acceptance is a hill climber that stops at the first tour no single move
// improves; nothing else in this configuration can leave it. The same search
// with history_growth restarts with longer and longer histories, so a shorter
// tour under the same step limit means stages started and found it. A factor
// close to 1 must still lengthen a one-entry history.
void testHistoryGrowthOnRandomTsp() {
    std::printf("== late acceptance: history growth on random TSP (100 cities) ==\n");
    auto solveWith = [&](double growth) {
        TspSolution s = buildRandomTsp(1, 100);
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::minutes(10);  // the step limit binds
        config.stop.step_limit = 600000;
        config.run.seed = 11;
        config.acceptance.history_length = 1;
        config.acceptance.history_growth = growth;
        TspCalculator calculator;
        Score result = optimaru::Solver<TspSolution>(config).solve(s, calculator);
        return -result.soft;  // tour length
    };
    const double fixed = solveWith(0.0);
    const double doubled = solveWith(2.0);
    const double slow = solveWith(1.2);
    std::printf("    history 1: tour = %.3f, growth 2: %.3f, growth 1.2: %.3f\n", fixed, doubled,
                slow);
    check(doubled < fixed - 1e-9, "a doubled history per stage finds a shorter tour");
    // By a margin, too: the stages follow each other soon enough.
    check(doubled < 0.97 * fixed, "and more than 3% shorter");
    check(slow < fixed - 1e-9, "a factor of 1.2 still lengthens a one-entry history");
    check(solveWith(1.0) == fixed, "a factor of 1 is off: the same tour as without");

    // Stages are late acceptance's: another rule, or a caller's acceptor,
    // searches the same with and without the factor.
    auto solveOther = [&](double growth, bool factory) {
        TspSolution s = buildRandomTsp(1, 100);
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::minutes(10);
        config.stop.step_limit = 200000;
        config.run.seed = 11;
        config.acceptance.rule = optimaru::AcceptanceRule::StepCountingHillClimbing;
        config.acceptance.history_growth = growth;
        optimaru::Solver<TspSolution> solver(config);
        if (factory) {
            solver.set_acceptor_factory([](const Score& initial) {
                return std::make_unique<optimaru::LateAcceptance>(50, initial);
            });
        }
        TspCalculator calculator;
        return -solver.solve(s, calculator).soft;
    };
    check(solveOther(2.0, false) == solveOther(0.0, false),
          "another acceptance rule ignores the factor");
    check(solveOther(2.0, true) == solveOther(0.0, true), "a custom acceptor ignores the factor");
}

// AcceptanceSettings::closing_descent. The history is far too long for the
// step limit, so late acceptance is still walking down when the solve ends.
void testClosingDescent() {
    std::printf("== late acceptance: the closing descent ==\n");
    constexpr std::int64_t kSteps = 100000;
    struct Run {
        double length = 0.0;
        std::vector<std::pair<std::int64_t, double>> bests;  // step, tour length
    };
    const auto solveWith = [](double part, const std::function<void(optimaru::Settings&)>& adjust,
                              bool factory = false) {
        TspSolution s = buildRandomTsp(2, 100);
        optimaru::Settings config;
        config.stop.time_limit = std::chrono::minutes(10);  // the step limit binds
        config.stop.step_limit = kSteps;
        config.run.seed = 11;
        config.acceptance.history_length = 50000;
        config.acceptance.closing_descent = part;
        Run run;
        config.run.on_new_best = [&run](std::int64_t step, const Score& score) {
            run.bests.emplace_back(step, -score.soft);
        };
        adjust(config);
        optimaru::Solver<TspSolution> solver(config);
        if (factory) {
            solver.set_acceptor_factory([](const Score& initial) {
                return std::make_unique<optimaru::LateAcceptance>(50000, initial);
            });
        }
        TspCalculator calculator;
        run.length = -solver.solve(s, calculator).soft;
        return run;
    };
    const auto unchanged = [](optimaru::Settings&) {};

    const Run without = solveWith(0.0, unchanged);
    const Run with = solveWith(0.1, unchanged);
    std::printf(
            "    100 cities, history 50000, %lld steps: tour = %.1f, descending at the end %.1f\n",
            static_cast<long long>(kSteps), without.length, with.length);
    check(with.length < 0.97 * without.length, "a tour more than 3% shorter than without it");
    // Up to there it is the same search, and from there one descent: every
    // step taken is no worse than the best, so the bests come one by one.
    const auto before = [](const Run& run) {
        std::vector<std::pair<std::int64_t, double>> bests;
        for (const auto& best : run.bests) {
            if (best.first < kSteps * 9 / 10) bests.push_back(best);
        }
        return bests;
    };
    check(before(with) == before(without), "nothing changes before the last tenth");
    check(with.bests.size() > before(with).size() + 20,
          "the last tenth finds one best after another");

    // It is late acceptance's: another rule, or a caller's acceptor, searches
    // the same with and without it.
    const auto deluge = [](optimaru::Settings& config) {
        config.acceptance.rule = optimaru::AcceptanceRule::StepCountingHillClimbing;
    };
    check(solveWith(0.1, deluge).bests == solveWith(0.0, deluge).bests,
          "another acceptance rule ignores it");
    check(solveWith(0.1, unchanged, true).bests == solveWith(0.0, unchanged, true).bests,
          "a custom acceptor ignores it");

    // A search in a later stage of history_growth has converged before.
    const auto stages = [](optimaru::Settings& config) {
        config.acceptance.history_length = 1;
        config.acceptance.history_growth = 2.0;
    };
    check(solveWith(0.1, stages).bests == solveWith(0.0, stages).bests, "a later stage ignores it");

    // Going back to the best solution keeps every table in step with it: the
    // kicks that follow the descent and the nearby moves read them.
    bool threw = false;
    try {
        solveWith(0.5, [](optimaru::Settings& config) {
            config.stop.step_limit = 6000;
            config.run.score_checks = optimaru::ScoreChecks::Full;
            config.perturbation.enabled = true;
            config.perturbation.unimproved_step_trigger = 200;
        });
    } catch (const optimaru::ScoreMismatchError&) {
        threw = true;
    }
    check(!threw, "it passes ScoreChecks::Full");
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

// ---------------------------------------------------------------------------
// DecomposedObjective: the plugin-style cost contract. Unit = worker,
// members = tasks currently assigned to it. Verifies that the incremental
// delta path (UnitConstraint::delta_cost), the full-re-cost fallback and a
// from-scratch recompute agree exactly at every step of a random walk —
// including a shaped (exponent != 1) constraint and a global constraint.
struct TaConflict final : optimaru::UnitConstraint<TaskAssignment> {
    std::vector<std::vector<char>> adj;
    TaConflict(const TaskAssignment& s, double weight)
        : UnitConstraint("conflict", weight, optimaru::Level::Hard),
          adj(s.assignment.size(), std::vector<char>(s.assignment.size(), 0)) {
        for (auto [a, b] : s.conflicts) adj[a][b] = adj[b][a] = 1;
    }
    double cost(const TaskAssignment&, int, const std::vector<int>& members) const override {
        double c = 0;
        for (std::size_t a = 0; a < members.size(); ++a) {
            for (std::size_t b = a + 1; b < members.size(); ++b) {
                if (adj[members[a]][members[b]]) c += 1;
            }
        }
        return c;
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const TaskAssignment&, int, const std::vector<int>& members,
                      int entity) const override {
        double c = 0;
        for (int t : members) {
            if (t != entity && adj[entity][t]) c += 1;
        }
        return c;
    }
};

template <bool WithDelta>
struct TaCost final : optimaru::UnitConstraint<TaskAssignment> {
    explicit TaCost(double weight, double exp = 1.0)
        : UnitConstraint(WithDelta ? "cost" : "cost (no delta)", weight, optimaru::Level::Soft) {
        exponent = exp;
    }
    double cost(const TaskAssignment& s, int unit, const std::vector<int>& members) const override {
        double c = 0;
        for (int t : members) c += static_cast<double>(s.cost[t][unit]);
        return c;
    }
    bool supports_delta() const override { return WithDelta; }
    double delta_cost(const TaskAssignment& s, int unit, const std::vector<int>&,
                      int entity) const override {
        return static_cast<double>(s.cost[entity][unit]);
    }
};

struct TaBalance final : optimaru::GlobalConstraint<TaskAssignment> {
    explicit TaBalance(double weight)
        : GlobalConstraint("balance", weight, optimaru::Level::Soft) {}
    std::vector<long> counts;
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        counts.clear();
        for (const auto& m : members_per_unit) counts.push_back(static_cast<long>(m.size()));
    }
    void on_unit_changed(const TaskAssignment&, int unit,
                         const std::vector<int>& members) override {
        counts[unit] = static_cast<long>(members.size());
    }
    bool supports_member_change() const override { return true; }
    void on_member_changed(const TaskAssignment& s, int unit, const std::vector<int>& members, int,
                           bool) override {
        on_unit_changed(s, unit, members);
    }
    double cost() const override {
        double c = 0;
        for (long n : counts) c += static_cast<double>(n) * static_cast<double>(n);
        return c;
    }
};

// The sum of squared worker loads, kept from joins and leaves alone.
struct TaJoinBalance final : optimaru::MemberChangeGlobalConstraint<TaskAssignment> {
    TaJoinBalance() : MemberChangeGlobalConstraint("joinBalance", 1.0, optimaru::Level::Soft) {}
    std::vector<long> counts;
    long squares = 0;
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        counts.clear();
        squares = 0;
        for (const auto& m : members_per_unit) {
            counts.push_back(static_cast<long>(m.size()));
            squares += counts.back() * counts.back();
        }
    }
    void on_member_changed(const TaskAssignment&, int unit, const std::vector<int>&, int,
                           bool joined) override {
        const long before = counts[unit];
        counts[unit] += joined ? 1 : -1;
        squares += counts[unit] * counts[unit] - before * before;
    }
    double cost() const override { return static_cast<double>(squares); }
};

void testMemberChangeGlobalConstraint() {
    std::printf("== MemberChangeGlobalConstraint ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;
    auto build = [&s] {
        auto calc = std::make_unique<optimaru::DecomposedObjective<TaskAssignment>>();
        calc->emplace<TaJoinBalance>();
        calc->rebuild(s);
        return calc;
    };
    auto calc = build();
    auto change = [&](int entity, int value) {
        calc->before_assign(entity);
        s.assignment[entity] = value;
        calc->after_assign(entity);
    };

    std::mt19937_64 rng(7);
    bool agrees = true;
    for (int step = 0; step < 2000; ++step) {
        // One draw per statement: the order two draws in one argument list
        // are made in is the compiler's choice.
        const int task = static_cast<int>(rng() % 6);
        // Occasionally unassign, so a leave without a join is exercised.
        const int worker = (rng() % 8 == 0) ? -1 : static_cast<int>(rng() % 4);
        change(task, worker);
        if (!(calc->score() == build()->score())) agrees = false;
    }
    check(agrees, "joins and leaves keep the aggregate equal to a fresh reset, 2000 moves");

    // A batched composite move, rejected: the inverse writes restore the
    // aggregate. From loads 3, 1, 1, 1 (squares 12) the move makes 1, 2, 2, 1
    // (squares 10), whatever the moves above left.
    const int loads[6] = {0, 0, 0, 1, 2, 3};
    for (int task = 0; task < 6; ++task) change(task, loads[task]);
    const Score before = calc->score();
    calc->begin_trial();
    calc->begin_batch();
    change(0, 1);
    change(1, 2);
    calc->end_batch();
    check(before == Score{0, -12.0} && calc->score() == Score{0, -10.0} &&
                  calc->score() == build()->score(),
          "... inside a batch too, for a move that changes it");
    calc->begin_rollback();
    calc->begin_batch();
    change(1, 0);
    change(0, 0);
    calc->end_batch();
    calc->end_trial(false);
    check(calc->score() == before, "... and a rolled-back move restores it");

    TaJoinBalance direct;
    check(direct.supports_member_change(), "supports_member_change() is true");
    bool thrown = false;
    try {
        direct.on_unit_changed(s, 0, {});
    } catch (const std::logic_error&) {
        thrown = true;
    }
    check(thrown, "on_unit_changed, which the objective never calls for it, throws");
}

// The squared loads again, with a move between two workers taken as one
// on_member_moved call; it counts the calls of both kinds.
struct TaMovedBalance final : optimaru::MemberChangeGlobalConstraint<TaskAssignment> {
    TaMovedBalance() : MemberChangeGlobalConstraint("movedBalance", 1.0, optimaru::Level::Soft) {}
    std::vector<long> counts;
    long squares = 0;
    int changed = 0;
    int moved = 0;
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        counts.clear();
        squares = 0;
        for (const auto& m : members_per_unit) {
            counts.push_back(static_cast<long>(m.size()));
            squares += counts.back() * counts.back();
        }
    }
    void step(int unit, long by) {
        const long before = counts[unit];
        counts[unit] += by;
        squares += counts[unit] * counts[unit] - before * before;
    }
    void on_member_changed(const TaskAssignment&, int unit, const std::vector<int>&, int,
                           bool joined) override {
        ++changed;
        step(unit, joined ? 1 : -1);
    }
    void on_member_moved(const TaskAssignment&, int, int from_unit,
                         const std::vector<int>& from_members, int to_unit,
                         const std::vector<int>& to_members) override {
        ++moved;
        // Both units' members are up to date when the call comes.
        if (static_cast<long>(from_members.size()) != counts[from_unit] - 1 ||
            static_cast<long>(to_members.size()) != counts[to_unit] + 1) {
            ++stale;
        }
        step(from_unit, -1);
        step(to_unit, 1);
    }
    double cost() const override { return static_cast<double>(squares); }
    int stale = 0;
};

void testMemberMovedHook() {
    std::printf("== MemberChangeGlobalConstraint::on_member_moved ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;
    auto calc = std::make_unique<optimaru::DecomposedObjective<TaskAssignment>>();
    auto owned = std::make_unique<TaMovedBalance>();
    TaMovedBalance& global = *owned;
    calc->add(std::move(owned));
    // The default on_member_moved: a leave, then a join.
    auto plain = std::make_unique<optimaru::DecomposedObjective<TaskAssignment>>();
    plain->emplace<TaJoinBalance>();
    calc->rebuild(s);
    plain->rebuild(s);
    auto change = [&](int entity, int value) {
        calc->before_assign(entity);
        plain->before_assign(entity);
        s.assignment[entity] = value;
        calc->after_assign(entity);
        plain->after_assign(entity);
    };
    std::mt19937_64 rng(11);
    bool agrees = true;
    int moves = 0;
    int lone = 0;
    for (int step = 0; step < 2000; ++step) {
        const int task = static_cast<int>(rng() % 6);
        const int worker = (rng() % 8 == 0) ? -1 : static_cast<int>(rng() % 4);
        const int from = s.assignment[task];
        if (from == worker) continue;
        (from >= 0 && worker >= 0 ? moves : lone) += 1;
        change(task, worker);
        if (!(calc->score() == plain->score())) agrees = false;
    }
    check(agrees && moves > 0 && lone > 0,
          "an override and the default (a leave, then a join) score alike, 2000 changes");
    check(global.moved == moves && global.changed == lone,
          "a move between two units is one on_member_moved; a lone leave or join is one "
          "on_member_changed");
    check(global.stale == 0, "on_member_moved sees both units' members updated");

    // A batched swap of two tasks between workers 1 and 2, rolled back by the
    // inverse writes: four moves, and the aggregate is back where it was.
    change(0, 1);
    change(1, 2);
    const Score before = calc->score();
    const int movedBefore = global.moved;
    calc->begin_trial();
    calc->begin_batch();
    change(0, 2);
    change(1, 1);
    calc->end_batch();
    const bool moveAgrees = calc->score() == plain->score();
    calc->begin_rollback();
    calc->begin_batch();
    change(1, 2);
    change(0, 1);
    calc->end_batch();
    calc->end_trial(false);
    check(moveAgrees && global.moved == movedBefore + 4 && calc->score() == before,
          "... inside a batch too, and a rolled-back swap restores it");
}

// The squared loads again, kept by a shared context that hears every join
// and leave itself; two globals read it and are sent no change.
struct TaLoadContext final : optimaru::SharedConstraintContext {
    std::vector<long> counts;
    long squares = 0;
    int heard = 0;
    std::uint64_t built = ~std::uint64_t{0};
    void build(const std::vector<std::vector<int>>& members_per_unit) {
        if (built == generation) return;
        built = generation;
        counts.clear();
        squares = 0;
        for (const auto& m : members_per_unit) {
            counts.push_back(static_cast<long>(m.size()));
            squares += counts.back() * counts.back();
        }
    }
    bool hears_member_changes() const override { return true; }
    void on_member_changed(int unit, int, bool joined) override {
        ++heard;
        const long before = counts[unit];
        counts[unit] += joined ? 1 : -1;
        squares += counts[unit] * counts[unit] - before * before;
    }
};

struct TaContextBalance final : optimaru::GlobalConstraint<TaskAssignment> {
    TaContextBalance(std::string name, bool through, const char* key = "ta.loads")
        : GlobalConstraint(std::move(name), 1.0, optimaru::Level::Soft),
          through(through),
          key(key) {}
    bool through;
    const char* key;
    TaLoadContext* context = nullptr;
    int told = 0;
    const char* shared_context_key() const override { return key; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TaLoadContext>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& shared) override {
        context = static_cast<TaLoadContext*>(&shared);
    }
    bool notified_through_context() const override { return through; }
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        context->build(members_per_unit);
    }
    void on_unit_changed(const TaskAssignment&, int, const std::vector<int>&) override { ++told; }
    double cost() const override { return static_cast<double>(context->squares); }
};

// A plain context, which hears nothing itself.
struct TaQuietContext final : optimaru::SharedConstraintContext {};
struct TaQuietReader final : optimaru::GlobalConstraint<TaskAssignment> {
    TaQuietReader() : GlobalConstraint("quiet", 1.0, optimaru::Level::Soft) {}
    const char* shared_context_key() const override { return "ta.quiet"; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TaQuietContext>();
    }
    bool notified_through_context() const override { return true; }
    void reset(const TaskAssignment&, const std::vector<std::vector<int>>&) override {}
    void on_unit_changed(const TaskAssignment&, int, const std::vector<int>&) override {}
    double cost() const override { return 0.0; }
};

// Adds a TaContextBalance and hands back the instance the objective keeps.
TaContextBalance& addBalance(optimaru::DecomposedObjective<TaskAssignment>& calc, std::string name,
                             bool through) {
    auto owned = std::make_unique<TaContextBalance>(std::move(name), through);
    TaContextBalance& kept = *owned;
    calc.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(owned)));
    return kept;
}

void testContextHearsMemberChanges() {
    std::printf("== SharedConstraintContext::hears_member_changes ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;
    optimaru::DecomposedObjective<TaskAssignment> calc;
    TaContextBalance& first = addBalance(calc, "first", true);
    TaContextBalance& second = addBalance(calc, "second", true);
    calc.rebuild(s);
    auto fresh = [&s] {
        optimaru::DecomposedObjective<TaskAssignment> other;
        other.emplace<TaJoinBalance>();
        other.rebuild(s);
        return other.score();
    };
    auto change = [&](int entity, int value) {
        calc.before_assign(entity);
        s.assignment[entity] = value;
        calc.after_assign(entity);
    };
    check(first.context == second.context, "the two globals share one context");
    std::mt19937_64 rng(11);
    bool agrees = true;
    int events = 0;
    for (int step = 0; step < 500; ++step) {
        const int task = static_cast<int>(rng() % 6);
        const int worker = (rng() % 8 == 0) ? -1 : static_cast<int>(rng() % 4);
        // The same value again is no change at all.
        if (worker != s.assignment[task])
            events += (s.assignment[task] >= 0 ? 1 : 0) + (worker >= 0 ? 1 : 0);
        change(task, worker);
        const Score once = fresh();
        if (!(calc.score() == Score{0, 2.0 * once.soft})) agrees = false;
    }
    check(agrees, "both globals read the context's total, equal to a fresh reset, 500 moves");
    check(first.context->heard == events,
          "the context hears each join and leave once, not once per global");
    check(first.told == 0 && second.told == 0, "the globals themselves are sent no change");

    // A rolled-back batched move: the context hears the inverse writes too.
    const Score before = calc.score();
    calc.begin_trial();
    calc.begin_batch();
    change(0, (s.assignment[0] + 1) % 4);
    change(1, (s.assignment[1] + 2) % 4);
    calc.end_batch();
    calc.begin_rollback();
    calc.begin_batch();
    change(1, (s.assignment[1] + 2) % 4);
    change(0, (s.assignment[0] + 3) % 4);
    calc.end_batch();
    calc.end_trial(false);
    check(calc.score() == before, "a rolled-back move restores the context's total");

    // A global sent its changes as usual next to the context: told on every
    // change, the context still hears each once.
    optimaru::DecomposedObjective<TaskAssignment> mixed;
    TaContextBalance& listening = addBalance(mixed, "listening", false);
    TaContextBalance& through = addBalance(mixed, "through", true);
    mixed.rebuild(s);
    const int heardBefore = listening.context->heard;
    const int task = 2;
    const int target = (s.assignment[task] + 1) % 4;
    const int moved = (s.assignment[task] >= 0 ? 1 : 0) + 1;
    mixed.before_assign(task);
    s.assignment[task] = target;
    mixed.after_assign(task);
    check(listening.context->heard - heardBefore == moved && listening.told == moved &&
                  through.told == 0,
          "a global that answers false is still told of each unit, the context hears each "
          "change once");

    std::string refusal;
    try {
        optimaru::DecomposedObjective<TaskAssignment> quiet;
        quiet.emplace<TaQuietReader>();
        quiet.rebuild(s);
    } catch (const std::logic_error& error) {
        refusal = error.what();
    }
    check(refusal.find("quiet: notified_through_context() needs a shared context") == 0,
          "a global notified through a context that hears nothing is refused at reset");

    refusal.clear();
    try {
        optimaru::DecomposedObjective<TaskAssignment> keyless;
        auto owned = std::make_unique<TaContextBalance>("keyless", true, nullptr);
        keyless.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(owned)));
        keyless.rebuild(s);
    } catch (const std::logic_error& error) {
        refusal = error.what();
    }
    check(refusal.find("keyless: notified_through_context() needs a shared context") == 0,
          "... and so is one with no shared context at all");
}

// The same squared loads on optimaru::ContextGlobalConstraint: the base binds,
// resets once per calculator reset and refuses another type under the key.
struct TaResetOnceLoads final : optimaru::ResetOnceContext {
    static constexpr const char* kKey = "ta.reset-once";
    std::vector<long> counts;
    long squares = 0;
    int builds = 0;
    std::vector<std::vector<int>> receivedMembers;
    void resetOnce(const TaskAssignment&, const std::vector<std::vector<int>>& members_per_unit) {
        if (!claimReset()) return;
        ++builds;
        receivedMembers = members_per_unit;
        counts.clear();
        squares = 0;
        for (const auto& m : members_per_unit) {
            counts.push_back(static_cast<long>(m.size()));
            squares += counts.back() * counts.back();
        }
    }
    bool hears_member_changes() const override { return true; }
    void on_member_changed(int unit, int, bool joined) override {
        const long before = counts[unit];
        counts[unit] += joined ? 1 : -1;
        squares += counts[unit] * counts[unit] - before * before;
    }
};
struct TaResetOnceBalance final
    : optimaru::ContextGlobalConstraint<TaskAssignment, TaResetOnceLoads> {
    explicit TaResetOnceBalance(std::string name)
        : ContextGlobalConstraint(std::move(name), 1.0, optimaru::Level::Soft) {}
    const TaResetOnceLoads& loads() const { return context(); }
    double cost() const override { return static_cast<double>(context().squares); }
};
// A unit constraint that reads the same context, bound the checked way.
struct TaLoadsReader final : optimaru::UnitConstraint<TaskAssignment> {
    TaLoadsReader() : UnitConstraint("loads reader", 1.0, optimaru::Level::Soft) {}
    const TaResetOnceLoads* loads = nullptr;
    const char* shared_context_key() const override { return TaResetOnceLoads::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TaResetOnceLoads>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        loads = &optimaru::shared_context_as<TaResetOnceLoads>(context);
    }
    double cost(const TaskAssignment&, int, const std::vector<int>& members) const override {
        return static_cast<double>(members.size());
    }
};

// A context that rebuilds from the solution alone, under the key of another type.
struct TaSolutionOnly final : optimaru::ResetOnceContext {
    static constexpr const char* kKey = "ta.reset-once";
    int builds = 0;
    void resetOnce(const TaskAssignment&) {
        if (claimReset()) ++builds;
    }
    bool hears_member_changes() const override { return true; }
};
struct TaSolutionOnlyReader final
    : optimaru::ContextGlobalConstraint<TaskAssignment, TaSolutionOnly> {
    TaSolutionOnlyReader() : ContextGlobalConstraint("solution-only", 1.0, optimaru::Level::Soft) {}
    int builds() const { return context().builds; }
    double cost() const override { return 0.0; }
};

void testContextGlobalConstraint() {
    std::printf("== optimaru::ContextGlobalConstraint / ResetOnceContext ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;
    optimaru::DecomposedObjective<TaskAssignment> calc;
    auto first = std::make_unique<TaResetOnceBalance>("first");
    auto second = std::make_unique<TaResetOnceBalance>("second");
    const TaResetOnceBalance& a = *first;
    const TaResetOnceBalance& b = *second;
    calc.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(first)));
    calc.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(second)));
    calc.rebuild(s);
    check(&a.loads() == &b.loads(), "the two globals share one context");
    check(a.loads().builds == 1, "the context is built once for both globals' resets");
    bool sameMembers = a.loads().receivedMembers.size() == 4;
    for (int t = 0; t < 6 && sameMembers; ++t) {
        const auto& members = a.loads().receivedMembers[s.assignment[t]];
        sameMembers = std::find(members.begin(), members.end(), t) != members.end();
    }
    check(sameMembers, "resetOnce(solution, members) receives the objective's members");
    calc.rebuild(s);
    check(a.loads().builds == 2, "... and once again on the next calculator reset");

    auto fresh = [&s] {
        optimaru::DecomposedObjective<TaskAssignment> other;
        other.emplace<TaJoinBalance>();
        other.rebuild(s);
        return other.score();
    };
    std::mt19937_64 rng(17);
    bool agrees = true;
    for (int step = 0; step < 300; ++step) {
        const int task = static_cast<int>(rng() % 6);
        const int worker = (rng() % 8 == 0) ? -1 : static_cast<int>(rng() % 4);
        calc.before_assign(task);
        s.assignment[task] = worker;
        calc.after_assign(task);
        if (!(calc.score() == Score{0, 2.0 * fresh().soft})) agrees = false;
    }
    check(agrees, "both globals read the context's total, equal to a fresh reset, 300 moves");

    optimaru::DecomposedObjective<TaskAssignment> plain;
    auto reader = std::make_unique<TaSolutionOnlyReader>();
    const TaSolutionOnlyReader& kept = *reader;
    plain.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(reader)));
    plain.rebuild(s);
    check(kept.builds() == 1, "a context that resets from the solution alone is reset once");

    optimaru::DecomposedObjective<TaskAssignment> mixed;
    auto global = std::make_unique<TaResetOnceBalance>("global");
    auto unit = std::make_unique<TaLoadsReader>();
    const TaResetOnceBalance& keptGlobal = *global;
    const TaLoadsReader& keptUnit = *unit;
    mixed.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(global)));
    mixed.add(std::unique_ptr<optimaru::UnitConstraint<TaskAssignment>>(std::move(unit)));
    mixed.rebuild(s);
    check(keptUnit.loads == &keptGlobal.loads(),
          "a unit constraint bound by shared_context_as reads the global's context");

    std::string refusal;
    optimaru::DecomposedObjective<TaskAssignment> clash;
    clash.emplace<TaSolutionOnlyReader>();
    try {
        // The second component binds when it is added, and is refused there.
        clash.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(
                std::make_unique<TaResetOnceBalance>("clash")));
    } catch (const std::logic_error& error) {
        refusal = error.what();
    }
    check(refusal.find("ta.reset-once: the shared context under this key is of another type") == 0,
          "a component whose context type differs under the same key is refused");

    TaResetOnceBalance direct("direct");
    bool thrown = false;
    try {
        direct.on_unit_changed(s, 0, {});
    } catch (const std::logic_error&) {
        thrown = true;
    }
    check(thrown, "on_unit_changed, which the objective never calls for it, throws");
}

void testDecomposedDeltaCalculator() {
    std::printf("== DecomposedObjective (delta path vs fallback vs recompute) ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;

    auto build = [&s](bool withDelta) {
        auto calc = std::make_unique<optimaru::DecomposedObjective<TaskAssignment>>();
        calc->add(std::make_unique<TaConflict>(s, 2.0));
        if (withDelta) {
            calc->emplace<TaCost<true>>(1.0, /*exponent=*/1.0);
            calc->emplace<TaCost<true>>(0.5, /*exponent=*/2.0);  // shaped, still delta
        } else {
            calc->emplace<TaCost<false>>(1.0, 1.0);
            calc->emplace<TaCost<false>>(0.5, 2.0);
        }
        calc->emplace<TaBalance>(0.25);
        return calc;
    };

    auto delta = build(true);
    auto fallback = build(false);
    delta->rebuild(s);
    fallback->rebuild(s);

    std::mt19937_64 rng(42);
    bool scores_agree = true;
    bool totalsAgree = true;
    for (int step = 0; step < 3000; ++step) {
        const int t = static_cast<int>(rng() % 6);
        // Occasionally unassign, so join/leave of the -1 "unit" is exercised.
        const int w = (rng() % 8 == 0) ? -1 : static_cast<int>(rng() % 4);
        delta->before_assign(t);
        fallback->before_assign(t);
        s.assignment[t] = w;
        delta->after_assign(t);
        fallback->after_assign(t);

        const Score ds = delta->score();
        if (!(ds == fallback->score())) scores_agree = false;
        auto fresh = build(true);
        fresh->rebuild(s);
        if (!(ds == fresh->score())) scores_agree = false;

        if (step % 500 == 0) {
            const auto a = delta->constraint_totals();
            const auto b = fresh->constraint_totals();
            for (std::size_t i = 0; i < a.size(); ++i) {
                if (std::abs(a[i].cost - b[i].cost) > 1e-9) totalsAgree = false;
            }
        }
    }
    check(scores_agree, "delta path == full-re-cost fallback == fresh recompute, 3000 moves");
    check(totalsAgree, "constraintTotals stay exact on the delta path");

    // Composite move + rejected-move fast rollback: fallback constraints are
    // re-costed once per touched unit, then restored from their transaction
    // snapshot while delta/global state follows the inverse variable writes.
    const Score beforeTrial = fallback->score();
    const int old0 = s.assignment[0];
    const int old1 = s.assignment[1];
    auto change = [&](int entity, int value) {
        fallback->before_assign(entity);
        s.assignment[entity] = value;
        fallback->after_assign(entity);
    };
    fallback->begin_trial();
    fallback->begin_batch();
    change(0, (old0 + 1) % 4);
    change(1, (old1 + 2) % 4);
    fallback->end_batch();
    auto candidateFresh = build(false);
    candidateFresh->rebuild(s);
    check(fallback->score() == candidateFresh->score(),
          "batched composite move == fresh recompute");

    fallback->begin_rollback();
    fallback->begin_batch();
    change(1, old1);
    change(0, old0);
    fallback->end_batch();
    fallback->end_trial(false);
    check(fallback->score() == beforeTrial,
          "rejected composite move restores the exact pre-move score");

    // An all-delta assembly the same way: the unit cells come back from the
    // snapshot, not from the inverse deltas.
    const Score beforeDeltaTrial = delta->score();
    auto deltaChange = [&](int entity, int value) {
        delta->before_assign(entity);
        s.assignment[entity] = value;
        delta->after_assign(entity);
    };
    delta->begin_trial();
    delta->begin_batch();
    deltaChange(0, (old0 + 1) % 4);
    deltaChange(1, (old1 + 2) % 4);
    delta->end_batch();
    delta->begin_rollback();
    delta->begin_batch();
    deltaChange(1, old1);
    deltaChange(0, old0);
    delta->end_batch();
    delta->end_trial(false);
    check(delta->score() == beforeDeltaTrial,
          "all-delta rejected move restores the exact pre-move score");
}

// ===========================================================================
// DecomposedObjective: sequence move previews
// ===========================================================================
// The calculator serves the engine's move previews for any assembly by
// re-costing the candidate list contents, and a global constraint joins in
// through its preview contract. Checked against the applied score on a
// three-route TSP for every move kind; a global without the contract must
// switch previews off for the whole assembly.
struct TspRouteLength final : optimaru::UnitConstraint<TspSolution> {
    TspRouteLength() : UnitConstraint("routeLength", 1.0, optimaru::Level::Soft) {}
    double cost(const TspSolution& s, int, const std::vector<int>& members) const override {
        return routeLength(s, members);
    }
};

// Longest route across the fleet: a statistic that does not decompose, with
// the per-route lengths kept so a preview can re-take the maximum.
struct TspLongestRoute final : optimaru::GlobalConstraint<TspSolution> {
    explicit TspLongestRoute(bool previews)
        : GlobalConstraint("longestRoute", 1.0, optimaru::Level::Soft), previews_(previews) {}
    void reset(const TspSolution& s, const std::vector<std::vector<int>>& members) override {
        lengths_.clear();
        for (const auto& m : members) lengths_.push_back(routeLength(s, m));
    }
    void on_unit_changed(const TspSolution& s, int unit, const std::vector<int>& members) override {
        lengths_[unit] = routeLength(s, members);
    }
    double cost() const override { return *std::max_element(lengths_.begin(), lengths_.end()); }
    bool supports_preview() const override { return previews_; }
    double preview_cost(const TspSolution& s, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        double longest = 0.0;
        for (std::size_t u = 0; u < lengths_.size(); ++u) {
            double length = lengths_[u];
            for (int i = 0; i < count; ++i)
                if (changes[i].unit == static_cast<int>(u))
                    length = routeLength(s, *changes[i].members);
            longest = std::max(longest, length);
        }
        return longest;
    }
    bool previews_;
    std::vector<double> lengths_;
};

// The piecewise form of the same two costs (see UnitConstraint::piecewise_cost):
// per-route prefix sums of the inter-city legs, forward and reversed, held in
// one SharedConstraintContext the calculator refreshes once per list change,
// so a preview is O(pieces) instead of a walk of the candidate route.
struct TspSumsContext final : optimaru::SharedConstraintContext {
    const TspSolution* solution = nullptr;
    std::vector<std::vector<double>> cumDist,
            cumRevDist;  // internal legs, index k = first k cities
    int refreshes = 0;

    void prepare(const TspSolution& s) {
        if (solution == &s && preparedGeneration == generation) return;
        solution = &s;
        preparedGeneration = generation;
        cumDist.assign(s.routes.size(), {});
        cumRevDist.assign(s.routes.size(), {});
    }
    void on_list_changed(int list) override {
        if (solution == nullptr) return;
        ++refreshes;
        const std::vector<int>& route = solution->routes[static_cast<std::size_t>(list)];
        std::vector<double>& fwd = cumDist[static_cast<std::size_t>(list)];
        std::vector<double>& rev = cumRevDist[static_cast<std::size_t>(list)];
        fwd.assign(route.size() + 1, 0.0);
        rev.assign(route.size() + 1, 0.0);
        for (std::size_t k = 1; k < route.size(); ++k) {
            fwd[k + 1] = fwd[k] + dist(*solution, route[k - 1], route[k]);
            rev[k + 1] = rev[k] + dist(*solution, route[k], route[k - 1]);
        }
    }
    // Closed-tour length of a route made of `pieces`.
    double lengthOf(const optimaru::ListPiece* pieces, int count) const {
        double total = 0.0;
        int first = -1, previous = -1, cities = 0;
        for (int i = 0; i < count; ++i) {
            const optimaru::ListPiece& piece = pieces[i];
            if (piece.size() <= 0) continue;
            int head, tail;
            if (piece.detached()) {
                head = tail = piece.begin;
            } else {
                const std::vector<int>& route =
                        solution->routes[static_cast<std::size_t>(piece.list)];
                head = route[static_cast<std::size_t>(piece.reversed ? piece.end - 1
                                                                     : piece.begin)];
                tail = route[static_cast<std::size_t>(piece.reversed ? piece.begin
                                                                     : piece.end - 1)];
                const std::vector<double>& sums =
                        piece.reversed ? cumRevDist[piece.list] : cumDist[piece.list];
                total += sums[static_cast<std::size_t>(piece.end)] -
                         sums[static_cast<std::size_t>(piece.begin + 1)];
            }
            if (previous >= 0) total += dist(*solution, previous, head);
            if (first < 0) first = head;
            previous = tail;
            cities += piece.size();
        }
        if (cities < 2) return 0.0;
        return total + dist(*solution, previous, first);
    }
    std::uint64_t preparedGeneration = 0;
};

struct TspRouteLengthSums final : optimaru::UnitConstraint<TspSolution> {
    explicit TspRouteLengthSums(bool piecewise = true)
        : UnitConstraint("routeLength", 1.0, optimaru::Level::Soft), piecewise_(piecewise) {}
    const char* shared_context_key() const override { return "tsp.sums"; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TspSumsContext>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& c) override {
        sums_ = static_cast<TspSumsContext*>(&c);
    }
    void on_reset(const TspSolution& s) override { sums_->prepare(s); }
    double cost(const TspSolution& s, int, const std::vector<int>& members) const override {
        ++costCalls;
        return routeLength(s, members);
    }
    bool supports_piecewise_preview() const override { return piecewise_; }
    bool piecewise_cost(const TspSolution&, int, const optimaru::ListPiece* pieces, int count,
                        double& out) const override {
        ++piecewiseCalls;
        out = sums_->lengthOf(pieces, count);
        return true;
    }
    bool piecewise_;
    TspSumsContext* sums_ = nullptr;
    mutable int costCalls = 0;
    mutable int piecewiseCalls = 0;
};

struct TspLongestRouteSums final : optimaru::GlobalConstraint<TspSolution> {
    TspLongestRouteSums() : GlobalConstraint("longestRoute", 1.0, optimaru::Level::Soft) {}
    const char* shared_context_key() const override { return "tsp.sums"; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TspSumsContext>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& c) override {
        sums_ = static_cast<TspSumsContext*>(&c);
    }
    void reset(const TspSolution& s, const std::vector<std::vector<int>>& members) override {
        sums_->prepare(s);
        lengths_.clear();
        for (const auto& m : members) lengths_.push_back(routeLength(s, m));
    }
    void on_unit_changed(const TspSolution& s, int unit, const std::vector<int>& members) override {
        lengths_[unit] = routeLength(s, members);
    }
    double cost() const override { return *std::max_element(lengths_.begin(), lengths_.end()); }
    bool supports_preview() const override { return true; }
    double preview_cost(const TspSolution& s, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        ++materializedCalls;
        return longest(changes, count, [&](const optimaru::PreviewedUnit& c) {
            return routeLength(s, *c.members);
        });
    }
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_preview_cost(const TspSolution&, const optimaru::PreviewedUnit* changes,
                                int count, double& out) const override {
        ++piecewiseCalls;
        out = longest(changes, count, [&](const optimaru::PreviewedUnit& c) {
            return sums_->lengthOf(c.pieces, c.piece_count);
        });
        return true;
    }
    template <typename LengthOf>
    double longest(const optimaru::PreviewedUnit* changes, int count, LengthOf&& lengthOf) const {
        double result = 0.0;
        for (std::size_t u = 0; u < lengths_.size(); ++u) {
            double length = lengths_[u];
            for (int i = 0; i < count; ++i)
                if (changes[i].unit == static_cast<int>(u)) length = lengthOf(changes[i]);
            result = std::max(result, length);
        }
        return result;
    }
    TspSumsContext* sums_ = nullptr;
    std::vector<double> lengths_;
    mutable int materializedCalls = 0;
    mutable int piecewiseCalls = 0;
};

void testDecomposedPiecewisePreviews() {
    std::printf("== DecomposedObjective: piecewise sequence previews ==\n");
    TspSolution s = buildRandomTsp(3, 24);
    for (int c = 0; c < 24; ++c) s.routes[c % 3].push_back(c);
    // The same harness run (same seed, hence the same moves) with the unit
    // constraint's piecewise contract on and off: both agree with the applied
    // score, and the piecewise run never calls cost() for a preview.
    struct Run {
        optimaru::testing::PreviewParity parity;
        int costCalls = 0, piecewiseUnit = 0, piecewiseGlobal = 0, materializedGlobal = 0;
    };
    auto run = [&](bool piecewise) {
        optimaru::DecomposedObjective<TspSolution> calculator;
        auto unitOwned = std::make_unique<TspRouteLengthSums>(piecewise);
        auto globalOwned = std::make_unique<TspLongestRouteSums>();
        TspRouteLengthSums* unit = unitOwned.get();
        TspLongestRouteSums* global = globalOwned.get();
        calculator.add(std::move(unitOwned));
        calculator.add(std::move(globalOwned));
        optimaru::Editor<TspSolution> editor(s, calculator);
        Run result;
        result.parity =
                optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/23, 3000);
        result.costCalls = unit->costCalls;
        result.piecewiseUnit = unit->piecewiseCalls;
        result.piecewiseGlobal = global->piecewiseCalls;
        result.materializedGlobal = global->materializedCalls;
        return result;
    };
    {
        const Run on = run(true);
        const Run off = run(false);
        std::printf(
                "    %d moves checked, %d previewed, %d declined; %d piecewise unit answers, "
                "%d piecewise global answers, %d materialized global answers; cost() calls "
                "%d piecewise vs %d materialized\n",
                on.parity.checked, on.parity.previewed, on.parity.declined, on.piecewiseUnit,
                on.piecewiseGlobal, on.materializedGlobal, on.costCalls, off.costCalls);
        check(on.parity.all_equal() && on.parity.declined == 0 && on.parity.previewed > 1500,
              "piecewise unit + piecewise global: every preview equals the applied score");
        check(on.piecewiseUnit >= on.parity.previewed &&
                      on.piecewiseGlobal == on.parity.previewed && on.materializedGlobal == 0,
              "an all-piecewise assembly never materializes a candidate route");
        check(off.parity.all_equal() && off.parity.checked == on.parity.checked &&
                      off.costCalls - on.costCalls >= on.parity.previewed,
              "piecewise previews do not call cost(); the materialized path does, once per "
              "previewed list");
    }
    {
        // The shared context prepared by a global alone (the unit constraint
        // beside it is the plain one): the calculator refreshes the context
        // only after every constraint's reset, so the eager context has the
        // solution when it builds its tables.
        optimaru::DecomposedObjective<TspSolution> calculator;
        calculator.emplace<TspRouteLength>();
        calculator.emplace<TspLongestRouteSums>();
        optimaru::Editor<TspSolution> editor(s, calculator);
        const optimaru::testing::PreviewParity parity =
                optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/31, 1500);
        check(parity.all_equal() && parity.declined == 0 && parity.previewed > 500,
              "a context prepared by a global alone: every preview equals the applied score");
    }
    {
        // Piecewise unit beside a materializing global: the unit still answers
        // from its sums, the global gets the written-out routes.
        optimaru::DecomposedObjective<TspSolution> calculator;
        auto unitOwned = std::make_unique<TspRouteLengthSums>();
        TspRouteLengthSums* unit = unitOwned.get();
        calculator.add(std::move(unitOwned));
        calculator.emplace<TspLongestRoute>(/*previews=*/true);
        optimaru::Editor<TspSolution> editor(s, calculator);
        const optimaru::testing::PreviewParity parity =
                optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/29, 2000);
        check(parity.all_equal() && parity.declined == 0 &&
                      unit->piecewiseCalls >= parity.previewed,
              "piecewise unit + materializing global: every preview equals the applied score");
    }
}

// ---------------------------------------------------------------------------
// Weight 0: an opt-in constraint that is off costs a move nothing.
// The same costs as TaCost and TaJoinBalance, counting what the objective
// asks of them.
template <bool WithDelta>
struct TaCountedCost final : optimaru::UnitConstraint<TaskAssignment> {
    explicit TaCountedCost(double weight)
        : UnitConstraint(WithDelta ? "counted cost" : "counted cost (no delta)", weight,
                         optimaru::Level::Soft) {}
    double cost(const TaskAssignment& s, int unit, const std::vector<int>& members) const override {
        ++costCalls;
        double c = 0;
        for (int t : members) c += static_cast<double>(s.cost[t][unit]);
        return c;
    }
    bool supports_delta() const override { return WithDelta; }
    double delta_cost(const TaskAssignment& s, int unit, const std::vector<int>&,
                      int entity) const override {
        ++deltaCalls;
        return static_cast<double>(s.cost[entity][unit]);
    }
    mutable long costCalls = 0;
    mutable long deltaCalls = 0;
};
struct TaCountedBalance final : optimaru::MemberChangeGlobalConstraint<TaskAssignment> {
    TaCountedBalance(const char* name, double weight, bool idle)
        : MemberChangeGlobalConstraint(name, weight, optimaru::Level::Soft), idle(idle) {}
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        ++resets;
        counts.clear();
        squares = 0;
        for (const auto& m : members_per_unit) {
            counts.push_back(static_cast<long>(m.size()));
            squares += counts.back() * counts.back();
        }
    }
    void on_member_changed(const TaskAssignment&, int unit, const std::vector<int>&, int,
                           bool joined) override {
        ++changes;
        const long before = counts[unit];
        counts[unit] += joined ? 1 : -1;
        squares += counts[unit] * counts[unit] - before * before;
    }
    double cost() const override { return static_cast<double>(squares); }
    bool idle_at_weight_zero() const override { return idle; }
    bool idle;
    std::vector<long> counts;
    long squares = 0;
    long resets = 0;
    long changes = 0;
};

// The same balance without the member-change fast path: the objective sends
// it on_unit_changed, at a batch end for the units a batch touched.
struct TaCountedUnitBalance final : optimaru::GlobalConstraint<TaskAssignment> {
    explicit TaCountedUnitBalance(double weight)
        : GlobalConstraint("idle unit balance", weight, optimaru::Level::Soft) {}
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        ++resets;
        counts.clear();
        for (const auto& m : members_per_unit) counts.push_back(static_cast<long>(m.size()));
    }
    void on_unit_changed(const TaskAssignment&, int unit,
                         const std::vector<int>& members) override {
        ++changes;
        counts[unit] = static_cast<long>(members.size());
    }
    double cost() const override {
        ++costCalls;
        double c = 0;
        for (long n : counts) c += static_cast<double>(n) * static_cast<double>(n);
        return c;
    }
    bool idle_at_weight_zero() const override { return true; }
    std::vector<long> counts;
    long resets = 0;
    long changes = 0;
    mutable long costCalls = 0;
};

void testWeightZeroIsLeftOutOfTheMoves() {
    std::printf("== DecomposedObjective: weight 0 is left out of the moves ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;

    struct Assembly {
        std::unique_ptr<optimaru::DecomposedObjective<TaskAssignment>> calc;
        TaCountedCost<true>* delta = nullptr;
        TaCountedCost<false>* recost = nullptr;
        TaCountedBalance* idle = nullptr;
        TaCountedBalance* notified = nullptr;
        TaCountedUnitBalance* idleUnit = nullptr;
    };
    // Three weighted constraints (a delta, a full re-cost, a global), alone
    // or with four picks at weight 0 placed between them.
    auto build = [&s](bool withZeros) {
        Assembly a;
        a.calc = std::make_unique<optimaru::DecomposedObjective<TaskAssignment>>();
        a.calc->add(std::make_unique<TaConflict>(s, 2.0));
        if (withZeros) {
            auto delta = std::make_unique<TaCountedCost<true>>(0.0);
            auto recost = std::make_unique<TaCountedCost<false>>(0.0);
            a.delta = delta.get();
            a.recost = recost.get();
            a.calc->add(std::move(delta));
            a.calc->add(std::move(recost));
        }
        a.calc->emplace<TaCost<false>>(0.5, /*exponent=*/2.0);
        if (withZeros) {
            auto idle = std::make_unique<TaCountedBalance>("idle balance", 0.0, true);
            auto notified = std::make_unique<TaCountedBalance>("notified balance", 0.0, false);
            auto idleUnit = std::make_unique<TaCountedUnitBalance>(0.0);
            a.idle = idle.get();
            a.notified = notified.get();
            a.idleUnit = idleUnit.get();
            a.calc->add(std::move(idle));
            a.calc->add(std::move(notified));
            a.calc->add(std::move(idleUnit));
        }
        a.calc->emplace<TaBalance>(0.25);
        a.calc->rebuild(s);
        return a;
    };
    Assembly zeros = build(true);
    Assembly plain = build(false);
    const long deltaCostsAtReset = zeros.delta->costCalls;
    const long recostCostsAtReset = zeros.recost->costCalls;
    check(deltaCostsAtReset > 0 && recostCostsAtReset > 0 && zeros.idle->resets == 1,
          "a reset costs every constraint, the ones at weight 0 included");

    auto change = [&](int entity, int value) {
        zeros.calc->before_assign(entity);
        plain.calc->before_assign(entity);
        s.assignment[entity] = value;
        zeros.calc->after_assign(entity);
        plain.calc->after_assign(entity);
    };
    std::mt19937_64 rng(11);
    bool same = true;
    for (int step = 0; step < 2000; ++step) {
        const int task = static_cast<int>(rng() % 6);
        const int worker = (rng() % 8 == 0) ? -1 : static_cast<int>(rng() % 4);
        change(task, worker);
        if (!(zeros.calc->score() == plain.calc->score())) same = false;
    }
    check(same, "the score is the weighted constraints' alone, bit for bit, 2000 moves");

    // A batched move and its rollback (the trial snapshot: the weighted full
    // re-cost needs it).
    const Score before = zeros.calc->score();
    const int old0 = s.assignment[0];
    const int old1 = s.assignment[1];
    for (auto* calc : {zeros.calc.get(), plain.calc.get()}) {
        calc->begin_trial();
        calc->begin_batch();
    }
    change(0, (old0 + 2) % 4);
    change(1, (old1 + 3) % 4);
    for (auto* calc : {zeros.calc.get(), plain.calc.get()}) calc->end_batch();
    const bool batched = zeros.calc->score() == plain.calc->score();
    for (auto* calc : {zeros.calc.get(), plain.calc.get()}) {
        calc->begin_rollback();
        calc->begin_batch();
    }
    change(1, old1);
    change(0, old0);
    for (auto* calc : {zeros.calc.get(), plain.calc.get()}) {
        calc->end_batch();
        calc->end_trial(false);
    }
    check(batched && zeros.calc->score() == before && plain.calc->score() == before,
          "... through a batched move and its rollback too");

    check(zeros.delta->deltaCalls == 0 && zeros.delta->costCalls == deltaCostsAtReset &&
                  zeros.recost->deltaCalls == 0 && zeros.recost->costCalls == recostCostsAtReset,
          "no move asks a unit constraint at weight 0, with the delta contract or without");
    check(zeros.idle->changes == 0 && zeros.idle->resets == 1 && zeros.idleUnit->changes == 0 &&
                  zeros.idleUnit->resets == 1 && zeros.idleUnit->costCalls == 0,
          "... nor a global that is idle at weight 0, on the member-change path or the unit one, "
          "and no score asks its cost()");
    check(zeros.notified->changes > 0,
          "... while a global at weight 0 that is not idle is sent every change");

    // The reports after those moves: every raw cost is the current
    // assignment's, as a fresh reset reports it.
    Assembly fresh = build(true);
    const auto reported = zeros.calc->constraint_costs();
    const auto expected = fresh.calc->constraint_costs();
    bool costsEqual = reported.size() == expected.size();
    for (std::size_t i = 0; costsEqual && i < reported.size(); ++i) {
        costsEqual = reported[i].name == expected[i].name &&
                     reported[i].unit_costs == expected[i].unit_costs;
    }
    check(costsEqual, "constraint_costs() reports the raw costs of the current assignment");
    check(zeros.delta->costCalls > deltaCostsAtReset &&
                  zeros.recost->costCalls > recostCostsAtReset && zeros.idle->resets == 2 &&
                  zeros.idleUnit->resets == 2,
          "... by costing there what the moves left out");
    const auto totals = zeros.calc->constraint_totals();
    const auto freshTotals = fresh.calc->constraint_totals();
    bool totalsEqual = totals.size() == freshTotals.size();
    for (std::size_t i = 0; totalsEqual && i < totals.size(); ++i) {
        totalsEqual = totals[i].cost == freshTotals[i].cost;
    }
    check(totalsEqual, "constraint_totals() agrees with a fresh reset");

    // A weight given later counts from the next reset on.
    zeros.delta->weight = 1.0;
    zeros.idle->weight = 1.0;
    zeros.calc->rebuild(s);
    change(0, (old0 + 1) % 4);
    check(zeros.delta->deltaCalls > 0 && zeros.idle->changes > 0,
          "with a weight again, both take part in the moves after the next reset");

    // Sequence shape: a list edit does not cost a unit constraint at weight 0
    // either.
    TspSolution tsp = buildRandomTsp(3, 24);
    for (int c = 0; c < 24; ++c) tsp.routes[c % 3].push_back(c);
    TspRouteLengthSums* off = nullptr;
    auto buildRoutes = [&tsp, &off](optimaru::DecomposedObjective<TspSolution>& routes) {
        routes.emplace<TspRouteLength>();
        auto owned = std::make_unique<TspRouteLengthSums>(/*piecewise=*/false);
        owned->weight = 0.0;
        off = owned.get();
        routes.add(std::move(owned));
        routes.rebuild(tsp);
    };
    optimaru::DecomposedObjective<TspSolution> routes;
    buildRoutes(routes);
    TspRouteLengthSums* const offOfRoutes = off;
    const int costsAtReset = offOfRoutes->costCalls;
    // The last city of route 0 goes to the end of route 1: previewed, then applied.
    Score previewed{};
    const bool served =
            routes.preview_segment_move(0, static_cast<int>(tsp.routes[0].size()) - 1, 1, 1,
                                        static_cast<int>(tsp.routes[1].size()), previewed);
    routes.before_list_edit(0);
    routes.before_list_edit(1);
    tsp.routes[1].push_back(tsp.routes[0].back());
    tsp.routes[0].pop_back();
    routes.after_list_edit(0);
    routes.after_list_edit(1);
    optimaru::DecomposedObjective<TspSolution> freshRoutes;
    buildRoutes(freshRoutes);
    check(offOfRoutes->costCalls == costsAtReset && routes.score() == freshRoutes.score(),
          "a list edit leaves a unit constraint at weight 0 out as well");
    check(served && previewed == routes.score(), "... and so did the preview of that edit");
    check(routes.constraint_costs()[1].unit_costs == freshRoutes.constraint_costs()[1].unit_costs &&
                  offOfRoutes->costCalls == costsAtReset + 3,
          "... and constraint_costs() costs it on the current lists");
}

void testDecomposedListPreviews() {
    std::printf("== DecomposedObjective: sequence move previews ==\n");
    TspSolution s = buildRandomTsp(3, 24);
    for (int c = 0; c < 24; ++c) s.routes[c % 3].push_back(c);

    auto run = [&](bool globalPreviews, int trials) {
        optimaru::DecomposedObjective<TspSolution> calculator;
        calculator.emplace<TspRouteLength>();
        calculator.emplace<TspLongestRoute>(globalPreviews);
        optimaru::Editor<TspSolution> editor(s, calculator);
        return optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/17, trials);
    };
    const optimaru::testing::PreviewParity served = run(true, 3000);
    std::printf("    %d moves checked, %d previewed, %d declined\n", served.checked,
                served.previewed, served.declined);
    check(served.all_equal() && served.declined == 0 && served.previewed > 1500,
          "unit + previewing global: every preview equals the applied score");
    const optimaru::testing::PreviewParity declined = run(false, 300);
    check(declined.previewed == 0 && declined.declined > 0,
          "a global without the preview contract declines every preview");
    {
        // has_previews(), what the iterated local search asks before a
        // draw: false until the solution is set, false with a previewless
        // global at a non-zero weight, true once that global weighs nothing.
        optimaru::DecomposedObjective<TspSolution> calculator;
        calculator.emplace<TspRouteLength>();
        auto previewless = std::make_unique<TspLongestRoute>(/*previews=*/false);
        TspLongestRoute* global = previewless.get();
        calculator.add(std::move(previewless));
        check(!calculator.has_previews(), "supportsPreviews() is false before the solution is set");
        calculator.rebuild(s);
        check(!calculator.has_previews(),
              "supportsPreviews() is false with a weighted global that cannot preview");
        global->weight = 0.0;
        calculator.rebuild(s);
        check(calculator.has_previews(),
              "supportsPreviews() is true once that global weighs nothing");
    }
}

// ===========================================================================
// ConstraintAssembly: state the cost function by name
// ===========================================================================
// A domain hands back a default assembly and the caller re-states only what
// differs. What has to hold: the tweaks land on the right component, the
// result scores exactly like the same assembly built by hand, and a name that
// is not in the assembly THROWS rather than silently changing nothing.
void testConstraintAssembly() {
    std::printf("== ConstraintAssembly (named, chained cost-function edits) ==\n");
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;

    // The domain's "defaults", as a factory would return them.
    auto defaults = [&s] {
        optimaru::ConstraintAssembly<TaskAssignment> assembly;
        assembly.add(std::make_unique<TaConflict>(s, 2.0));
        assembly.emplace<TaCost<true>>(1.0, /*exponent=*/1.0);
        assembly.emplace<TaBalance>(0.25);
        return assembly;
    };

    check(defaults().size() == 3, "the factory hands back every default component");
    check(defaults().contains("conflict") && defaults().contains("balance"),
          "components are addressable by the names they carry");

    // Named edits == the same assembly built by hand, scored on one solution.
    auto scoreOf = [&s](optimaru::ConstraintAssembly<TaskAssignment> assembly) {
        optimaru::DecomposedObjective<TaskAssignment> calc;
        assembly.into(calc);
        calc.rebuild(s);
        return calc.score();
    };

    optimaru::ConstraintAssembly<TaskAssignment> byHand;
    byHand.add(std::make_unique<TaConflict>(s, 5.0));  // conflict re-weighted
    byHand.emplace<TaBalance>(0.25);                   // cost dropped
    check(scoreOf(defaults().weight("conflict", 5.0).drop("cost")) == scoreOf(std::move(byHand)),
          "weight() + drop() == the same assembly listed by hand");

    // only() keeps exactly what it names.
    auto isolated = defaults().only({"balance"});
    check(isolated.size() == 1 && isolated.contains("balance"),
          "only() keeps just the named components");

    // add() replaces by name rather than double-counting.
    auto replaced = defaults();
    replaced.add(std::make_unique<TaConflict>(s, 9.0));
    check(replaced.size() == 3, "add() of an existing name replaces instead of appending");

    // A level flip is a word, not a make_unique dance.
    auto flipped = defaults().soft("conflict");
    optimaru::DecomposedObjective<TaskAssignment> flippedCalc;
    flipped.into(flippedCalc);
    flippedCalc.rebuild(s);
    check(flippedCalc.score().hard == 0,
          "soft() empties the hard level of a formerly hard constraint");

    // Typos must not silently leave the cost function unchanged.
    int threw = 0;
    for (auto&& edit : {std::function<void()>([&] { defaults().weight("conflcit", 1.0); }),
                        std::function<void()>([&] { defaults().drop("nope"); }),
                        std::function<void()>([&] { defaults().only({"balance", "nope"}); })}) {
        try {
            edit();
        } catch (const std::invalid_argument&) {
            ++threw;
        }
    }
    check(threw == 3, "an unknown constraint name throws on weight/drop/only");

    // A name held several times: its name alone does not say which instance,
    // so every by-name edit and lookup throws instead of touching the first
    // and leaving the others in the score.
    auto repeated = [&] { return defaults().add_instance(std::make_unique<TaConflict>(s, 3.0)); };
    check(repeated().size() == 4 && repeated().instance_count("conflict") == 2 &&
                  repeated().instance_count("cost") == 1 && repeated().instance_count("nope") == 0,
          "instance_count() counts the instances of a name");
    const std::vector<std::function<void()>> ambiguous = {
            [&] { repeated().weight("conflict", 0.0); },
            [&] { repeated().level("conflict", optimaru::Level::Soft); },
            [&] { repeated().hard("conflict"); },
            [&] { repeated().soft("conflict"); },
            [&] { repeated().exponent("conflict", 2.0); },
            [&] { repeated().offset("conflict", 1.0); },
            [&] { repeated().clip("conflict", false); },
            [&] { repeated().find("conflict"); },
            [&] { repeated().drop("conflict"); },
            [&] { repeated().add(std::make_unique<TaConflict>(s, 9.0)); },
    };
    threw = 0;
    for (const auto& edit : ambiguous) {
        try {
            edit();
        } catch (const std::invalid_argument&) {
            ++threw;
        }
    }
    check(threw == static_cast<int>(ambiguous.size()),
          "a by-name edit or lookup of a name held several times throws");

    // The instance overloads say which one (from 0, in the order added).
    check(repeated().find("conflict", 0)->weight == 2.0 &&
                  repeated().find("conflict", 1)->weight == 3.0 &&
                  repeated().find("conflict", 2) == nullptr &&
                  repeated().find("nope", 0) == nullptr,
          "find(name, instance) reads one instance, nullptr past the last");
    check(scoreOf(repeated().weight("conflict", 1, 0.0)) == scoreOf(defaults()),
          "weight(name, 1, 0) takes the second instance out of the score");
    check(scoreOf(repeated().weight("conflict", 0, 5.0).drop("conflict", 1)) ==
                  scoreOf(defaults().weight("conflict", 5.0)),
          "weight(name, 0, w) + drop(name, 1) == the single instance re-weighted");
    check(scoreOf(repeated().soft("conflict", 0).soft("conflict", 1)).hard == 0,
          "soft(name, instance) flips each instance");
    auto knobs = repeated()
                         .soft("conflict", 0)
                         .level("conflict", 1, optimaru::Level::Soft)
                         .hard("conflict", 1)
                         .clip("conflict", 1, false)
                         .exponent("conflict", 1, 2.0)
                         .offset("conflict", 0, 1.0);
    const optimaru::ConstraintMetadata& first = *knobs.find("conflict", 0);
    const optimaru::ConstraintMetadata& other = *knobs.find("conflict", 1);
    check(first.level == optimaru::Level::Soft && first.clip && first.exponent == 1.0 &&
                  first.offset == 1.0 && other.level == optimaru::Level::Hard && !other.clip &&
                  other.exponent == 2.0 && other.offset == 0.0,
          "level / hard / clip / exponent / offset by instance leave the other instance alone");
    auto second = repeated().drop("conflict", 0);
    check(second.instance_count("conflict") == 1 && second.find("conflict")->weight == 3.0,
          "after drop(name, 0) the name is unambiguous again and names the former second");
    auto none = repeated().drop_all("conflict");
    check(none.size() == 2 && !none.contains("conflict"), "drop_all() removes every instance");
    check(repeated().only({"conflict"}).size() == 2, "only() keeps every instance of a name");
    threw = 0;
    for (auto&& edit : {std::function<void()>([&] { repeated().weight("conflict", 2, 1.0); }),
                        std::function<void()>([&] { repeated().drop("conflict", 2); }),
                        std::function<void()>([&] { repeated().weight("nope", 0, 1.0); }),
                        std::function<void()>([&] { repeated().drop_all("nope"); })}) {
        try {
            edit();
        } catch (const std::invalid_argument&) {
            ++threw;
        }
    }
    check(threw == 4, "an instance or a name the assembly does not hold throws");

    // into() spends the assembly: the components moved out.
    auto spent = defaults();
    optimaru::DecomposedObjective<TaskAssignment> sink;
    spent.into(sink);
    check(spent.empty(), "into() leaves the assembly empty");
    std::printf("\n");
}

// ===========================================================================
// solver_config.hpp: the Config bases, their Settings, and parallel starts
// ===========================================================================
namespace {

// What solve_parallel_starts needs of a problem: copies, and a score.
struct ToyProblem {
    Score score{0, 0.0};
    int solved_by = -1;  // the start that wrote this copy
    std::vector<int> values{0, 0, 0};
};

struct ToyConfig : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
    double ruin_recreate_as_move_weight = 0.25;
    int ruin_recreate_as_move_max_ruin = 7;
};

struct AcceptingConfig : optimaru::SolverConfigBase<Score>, optimaru::AcceptanceConfig {};

// A start that "searches" until the run's stop flag is raised (30 s at most).
bool waitForStop(const ToyConfig& start) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!start.stop_flag->load() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::yield();
    }
    return start.stop_flag->load();
}

}  // namespace

void testSolverConfig() {
    std::printf("== solver_config.hpp: settings_from, check_config, solve_parallel_starts ==\n");
    {  // settings_from puts every field of the two bases in its place.
        ToyConfig config;
        config.time_limit = std::chrono::milliseconds(1234);
        config.target_score = Score{0, -5.0};
        config.stall_time_limit = std::chrono::milliseconds(77);
        config.step_limit = 11;
        config.stall_step_limit = 13;
        config.seed = 99;
        config.parallel_solver_count = 6;
        config.score_checks = optimaru::ScoreChecks::Full;
        int calls = 0;
        config.on_new_best = [&calls](std::int64_t, const Score&) { ++calls; };
        config.ruin_recreate = false;
        config.ruin_recreate_unimproved_step_trigger = 3;
        config.ruin_recreate_min_ruin_fraction = 0.2;
        config.ruin_recreate_max_ruin_fraction = 0.4;
        config.ruin_recreate_max_ruin_count = 9;
        config.ruin_recreate_operator_decay = 0.5;
        config.ruin_recreate_rewards = {4.0, 3.0, 2.0, 1.0};
        config.ruin_recreate_polish_steps = 17;
        const optimaru::Settings settings = optimaru::settings_from(config);
        const optimaru::Limits& limits = settings.stop;
        check(settings.run.seed == 99 && settings.run.score_checks == optimaru::ScoreChecks::Full &&
                      limits.time_limit == std::chrono::milliseconds(1234) &&
                      limits.stall_time_limit == std::chrono::milliseconds(77) &&
                      limits.step_limit == 11 && limits.stall_step_limit == 13,
              "settings_from: the seed, the score checks and the four limits");
        settings.run.on_new_best(1, Score{0, 0.0});
        check(limits.target_score == Score{0, -5.0} && calls == 1,
              "settings_from: target_score and on_new_best of an engine-Score Config");
        const optimaru::PerturbationSettings& kicks = settings.perturbation;
        check(!settings.perturbation.enabled &&
                      settings.perturbation.unimproved_step_trigger == 3 &&
                      kicks.min_ruin_fraction == 0.2 && kicks.max_ruin_fraction == 0.4 &&
                      kicks.max_ruin_count == 9 && settings.ruin_recreate.operator_decay == 0.5 &&
                      settings.ruin_recreate.rewards == std::vector<double>({4.0, 3.0, 2.0, 1.0}) &&
                      kicks.polish_steps == 17,
              "settings_from: the ruin & recreate knobs");
        check(settings.strategies.ruin_recreate_weight == 0.25 &&
                      settings.strategies.ruin_recreate_max_ruin == 7,
              "settings_from: the two as-move knobs of a Config that declares them");
        check(settings.run.parallel_starts == 1,
              "settings_from leaves parallel_starts alone (how the starts run is the solver's)");
        const optimaru::Settings defaults = optimaru::settings_from(ToyConfig{});
        check(defaults.stop.target_score == Score::unreachable() && !defaults.run.on_new_best &&
                      defaults.perturbation.enabled,
              "settings_from: a default Config never stops on its target, reports nothing, kicks");
    }
    {  // check_config
        ToyConfig config;
        config.ruin_recreate_rewards = {1.0, 2.0};
        bool refused = false;
        try {
            optimaru::check_config(config);
        } catch (const std::invalid_argument&) {
            refused = true;
        }
        bool accepted = true;
        try {
            optimaru::check_config(ToyConfig{});
        } catch (const std::invalid_argument&) {
            accepted = false;
        }
        check(refused && accepted, "check_config refuses anything but four rewards");
    }
    {  // What each start is handed, and which candidate wins.
        ToyConfig config;
        config.seed = 40;
        config.parallel_solver_count = 4;
        config.on_new_best = [](std::int64_t, const Score&) {};
        ToyProblem problem;
        std::vector<std::uint64_t> seeds(4);
        std::vector<int> counts(4);
        std::vector<int> reports(4);
        // Copies of the pointer, not its address: the run's flag is freed when
        // solve_parallel_starts returns, and the check below reads it after that.
        std::vector<std::shared_ptr<std::atomic<bool>>> flags(4);
        // Addresses to compare only: the copies are gone once the run returns.
        std::vector<const ToyProblem*> candidates(4);
        const int* held = &problem.values[1];  // as a Python object holds an element
        optimaru::solve_parallel_starts(
                config, problem, [&](const ToyConfig& start, ToyProblem& candidate, int i) {
                    const auto index = static_cast<std::size_t>(i);
                    seeds[index] = start.seed;
                    counts[index] = start.parallel_solver_count;
                    reports[index] = start.on_new_best ? 1 : 0;
                    flags[index] = start.stop_flag;
                    candidates[index] = &candidate;
                    // Starts 1 and 2 tie for the best score.
                    candidate.score = Score{0, i == 1 || i == 2 ? -1.0 : -5.0};
                    candidate.solved_by = i;
                    for (int& value : candidate.values) value = 10 + i;
                });
        check(seeds == std::vector<std::uint64_t>({40, 41, 42, 43}),
              "solve_parallel_starts: start i searches with seed + i");
        check(counts == std::vector<int>({1, 1, 1, 1}),
              "solve_parallel_starts: every start is one start");
        check(reports == std::vector<int>({1, 0, 0, 0}),
              "solve_parallel_starts: only start 0 reports new bests");
        check(flags[0] != nullptr && !flags[0]->load() &&
                      std::count(flags.begin(), flags.end(), flags[0]) == 4,
              "solve_parallel_starts: the starts share one stop flag, lowered");
        const bool ownCopies =
                std::count(candidates.begin(), candidates.end(), &problem) == 0 &&
                std::set<const ToyProblem*>(candidates.begin(), candidates.end()).size() == 4;
        check(ownCopies, "solve_parallel_starts: every start searches a copy of its own");
        check(problem.solved_by == 1 && problem.score == Score{0, -1.0},
              "solve_parallel_starts: the best score wins, the lowest start on ties");
        check(held == &problem.values[1] && *held == 11,
              "solve_parallel_starts: an element taken before the solve reads the solution");
        check(config.seed == 40 && config.parallel_solver_count == 4 && !config.stop_flag,
              "solve_parallel_starts leaves the caller's Config as it was");
    }
    {  // A start that reaches the target ends the run: the others stop and
        // hand over their best so far, and the best of all still wins.
        ToyConfig config;
        config.parallel_solver_count = 3;
        config.target_score = Score{0, -10.0};
        ToyProblem problem;
        std::atomic<int> stopped{0};
        const auto began = std::chrono::steady_clock::now();
        optimaru::solve_parallel_starts(
                config, problem, [&stopped](const ToyConfig& start, ToyProblem& candidate, int i) {
                    candidate.solved_by = i;
                    if (i == 1) {  // at the target straight away
                        candidate.score = Score{0, -10.0};
                        return;
                    }
                    if (waitForStop(start)) ++stopped;
                    // What these two had when they were stopped: start 2 beyond
                    // the target, start 0 short of it.
                    candidate.score = Score{0, i == 2 ? -5.0 : -20.0};
                });
        const double seconds =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        check(stopped.load() == 2 && seconds < 10.0,
              "solve_parallel_starts: a start that reaches the target stops the others");
        check(problem.solved_by == 2 && problem.score == Score{0, -5.0},
              "solve_parallel_starts: the best of all starts wins, not the first at the target");
    }
    {  // No start reaches the target: nobody is stopped, each runs to its end.
        ToyConfig config;
        config.parallel_solver_count = 3;
        config.target_score = Score{0, 0.0};
        ToyProblem problem;
        std::atomic<int> stopped{0};
        optimaru::solve_parallel_starts(
                config, problem, [&stopped](const ToyConfig& start, ToyProblem& candidate, int i) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(20 * (3 - i)));
                    if (start.stop_flag->load()) ++stopped;
                    candidate.score = Score{0, -1.0 - i};
                    candidate.solved_by = i;
                });
        check(stopped.load() == 0 && problem.solved_by == 0,
              "solve_parallel_starts: a target no start reaches stops nobody");
    }
    {  // One start (anything below two): no copy, no thread, the Config as it is.
        for (const int count : {1, 0, -3}) {
            ToyConfig config;
            config.seed = 7;
            config.parallel_solver_count = count;
            ToyProblem problem;
            const ToyConfig* seenConfig = nullptr;
            const ToyProblem* seenProblem = nullptr;
            int index = -1;
            const std::thread::id caller = std::this_thread::get_id();
            bool onCallerThread = false;
            optimaru::solve_parallel_starts(
                    config, problem, [&](const ToyConfig& start, ToyProblem& candidate, int i) {
                        seenConfig = &start;
                        seenProblem = &candidate;
                        index = i;
                        onCallerThread = std::this_thread::get_id() == caller;
                    });
            check(seenConfig == &config && seenProblem == &problem && index == 0 && onCallerThread,
                  "solve_parallel_starts: parallel_solver_count " + std::to_string(count) +
                          " solves the problem itself, on the calling thread");
        }
    }
    {  // A start that throws: the others stop, the error is rethrown, the
        // problem is left as it was.
        ToyConfig config;
        config.parallel_solver_count = 3;
        ToyProblem problem;
        problem.score = Score{-3, -3.0};
        std::atomic<int> stopped{0};
        std::string caught;
        const auto began = std::chrono::steady_clock::now();
        try {
            optimaru::solve_parallel_starts(
                    config, problem,
                    [&stopped](const ToyConfig& start, ToyProblem& candidate, int i) {
                        if (i == 1) throw std::runtime_error("start 1 failed");
                        if (waitForStop(start)) ++stopped;
                        candidate.score = Score{0, 0.0};
                        candidate.solved_by = i;
                    });
        } catch (const std::runtime_error& error) {
            caught = error.what();
        }
        const double seconds =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        check(caught == "start 1 failed",
              "solve_parallel_starts rethrows a start's exception on the calling thread");
        check(stopped.load() == 2 && seconds < 10.0,
              "solve_parallel_starts: the other starts see the stop flag raised (no 30 s wait)");
        check(problem.score == Score{-3, -3.0} && problem.solved_by == -1,
              "solve_parallel_starts: a failed run leaves the problem as it was");
    }
    {  // Two starts fail: the one rethrown is the first in start order, not the
        // first in time (start 0 fails only after start 2 has).
        ToyConfig config;
        config.parallel_solver_count = 3;
        ToyProblem problem;
        std::string caught;
        try {
            optimaru::solve_parallel_starts(config, problem,
                                            [](const ToyConfig& start, ToyProblem&, int i) {
                                                if (i == 2)
                                                    throw std::runtime_error("start 2 failed");
                                                waitForStop(start);
                                                if (i == 0)
                                                    throw std::runtime_error("start 0 failed");
                                            });
        } catch (const std::runtime_error& error) {
            caught = error.what();
        }
        check(caught == "start 0 failed",
              "solve_parallel_starts: of two failures, the first in start order is rethrown");
    }
    {  // A thread that cannot be created (injected before start 1): the start
        // already running is stopped and joined, and the error comes out here.
        ToyConfig config;
        config.parallel_solver_count = 3;
        ToyProblem problem;
        std::atomic<int> stopped{0};
        optimaru::worker_thread_start_hook = [](int index) {
            if (index == 1) {
                throw std::system_error(
                        std::make_error_code(std::errc::resource_unavailable_try_again),
                        "injected thread creation failure");
            }
        };
        const auto began = std::chrono::steady_clock::now();
        bool caught = false;
        try {
            optimaru::solve_parallel_starts(
                    config, problem,
                    [&stopped](const ToyConfig& start, ToyProblem& candidate, int i) {
                        if (waitForStop(start)) ++stopped;
                        candidate.solved_by = i;
                    });
        } catch (const std::system_error& error) {
            caught = std::string(error.what()).find("injected") != std::string::npos;
        }
        optimaru::worker_thread_start_hook = nullptr;
        const double seconds =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        check(caught && stopped.load() == 1 && seconds < 10.0 && problem.solved_by == -1,
              "solve_parallel_starts: a thread creation failure stops and joins the start "
              "already running, is rethrown, and leaves the problem as it was");
    }
    std::printf("\n");
}

void testAcceptanceConfig() {
    std::printf("== solver_config.hpp: AcceptanceConfig ==\n");
    {  // The defaults are the engine's, with the automatic starting temperature on.
        const optimaru::AcceptanceSettings engine;
        const optimaru::AcceptanceSettings from =
                optimaru::settings_from(AcceptingConfig{}).acceptance;
        check(from.rule == engine.rule && from.tabu_tenure == engine.tabu_tenure &&
                      from.start_temperature == engine.start_temperature &&
                      from.water_level_step == engine.water_level_step &&
                      from.recount_interval == engine.recount_interval &&
                      from.rrt_start_gap == engine.rrt_start_gap &&
                      from.rrt_end_gap == engine.rrt_end_gap,
              "an untouched AcceptanceConfig keeps the engine's acceptance settings");
        check(from.start_temperature_fraction == 0.01,
              "... and asks for the automatic starting temperature, 1% of the start");
    }
    {  // settings_from puts every field in its place.
        AcceptingConfig config;
        config.rule = optimaru::AcceptanceRule::GreatDeluge;
        config.tabu_tenure = 3;
        config.start_temperature = {2, 50.0};
        config.simulated_annealing_temperature_fraction = 0.05;
        config.water_level_step = {1, 0.25};
        config.recount_interval = 9;
        config.record_to_record_start_gap = 0.3;
        config.record_to_record_end_gap = 0.1;
        const optimaru::AcceptanceSettings from = optimaru::settings_from(config).acceptance;
        check(from.rule == optimaru::AcceptanceRule::GreatDeluge && from.tabu_tenure == 3 &&
                      from.start_temperature == Score{2, 50.0} &&
                      from.start_temperature_fraction == 0.05 &&
                      from.water_level_step == Score{1, 0.25} && from.recount_interval == 9 &&
                      from.rrt_start_gap == 0.3 && from.rrt_end_gap == 0.1,
              "settings_from: the rule and the parameters of every rule");
    }
    {  // check_config refuses what no rule can run with, in the Python setters' words.
        auto refusal = [](AcceptingConfig config) -> std::string {
            try {
                optimaru::check_config(config);
            } catch (const std::invalid_argument& error) {
                return error.what();
            }
            return "";
        };
        AcceptingConfig tabu, zero, interval, temperature, fraction, step, start, end;
        tabu.tabu_tenure = -1;
        zero.simulated_annealing_temperature_fraction = 0.0;
        interval.recount_interval = 0;
        temperature.start_temperature = {0, std::numeric_limits<double>::quiet_NaN()};
        fraction.simulated_annealing_temperature_fraction = std::numeric_limits<double>::infinity();
        step.water_level_step = {-1, 0.0};
        start.record_to_record_start_gap = std::numeric_limits<double>::infinity();
        end.record_to_record_end_gap = -0.1;
        const std::string fractionWords =
                "simulated_annealing_temperature_fraction must be finite and > 0";
        check(refusal(AcceptingConfig{}).empty(), "check_config accepts the defaults");
        check(refusal(tabu) == "entity_tabu_size must be >= 0" &&
                      refusal(interval) == "step_counting_hill_climbing_size must be positive",
              "check_config: a negative tabu tenure, a zero recount interval");
        check(refusal(zero) == fractionWords && refusal(fraction) == fractionWords &&
                      refusal(temperature) ==
                              "simulated_annealing_starting_temperature must be finite and >= 0" &&
                      refusal(step) == "great_deluge_water_level_step must be finite and >= 0",
              "check_config: a fraction, a temperature or a step that is not finite or too low");
        check(refusal(start) == "record_to_record_start_gap must be finite and >= 0" &&
                      refusal(end) == "record_to_record_end_gap must be finite and >= 0",
              "check_config: each record-to-record gap, by its name");
    }
    // The automatic starting temperature: hard 0, the fraction of the start's
    // soft magnitude, at least 1.
    check(optimaru::automatic_start_temperature(-250.0, 0.01) == Score{0, 2.5} &&
                  optimaru::automatic_start_temperature(400.0, 0.5) == Score{0, 200.0} &&
                  optimaru::automatic_start_temperature(-40.0, 0.01) == Score{0, 1.0},
          "automatic_start_temperature");
    // ... of the soft level alone: three unassigned units on a medium level
    // folded at 10^9 must not set the temperature.
    check(optimaru::unfolded_soft<FoldedToy>(Score{0, -3e9 - 250.0}) == -250.0 &&
                  optimaru::unfolded_soft<FoldedToy>(Score{0, -250.0}) == -250.0 &&
                  optimaru::unfolded_soft<TaskAssignment>(Score{0, -3e9 - 250.0}) == -3e9 - 250.0,
          "unfolded_soft drops a medium level folded into the soft, and nothing else");
    // What one packed number cannot give back: a soft level of a whole unit
    // or more loses its units (a lower temperature, never none).
    check(optimaru::unfolded_soft<FoldedToy>(Score{0, -3e9 - 2e9 - 250.0}) == -250.0,
          "... a soft level beyond the unit comes back without its whole units");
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

void testHardMediumSoftScore() {
    std::printf("== HardMediumSoftScore ==\n");
    using optimaru::HardMediumSoftScore;
    using optimaru::kNoLevelFloor;
    const optimaru::MediumFold fold = optimaru::MediumFold::into_soft(1e9);
    const double inf = std::numeric_limits<double>::infinity();

    check(HardMediumSoftScore{0, -1, 0} < HardMediumSoftScore{0, 0, -99} &&
                  HardMediumSoftScore{-1, 0, 0} < HardMediumSoftScore{0, -99, -99} &&
                  HardMediumSoftScore{0, 0, -2} < HardMediumSoftScore{0, 0, -1},
          "hard dominates medium, medium dominates soft");
    check(HardMediumSoftScore{0, -5, -7}.feasible() && !HardMediumSoftScore{-1, 0, 0}.feasible(),
          "feasible when hard >= 0");
    check(HardMediumSoftScore{-1, -20, -300}.str() == "-1hard/-20medium/-300soft", "str()");
    check(HardMediumSoftScore{0, 0, 0} < HardMediumSoftScore::unreachable(),
          "unreachable() is above the best score");

    const HardMediumSoftScore score{-2, -3, -45};
    const Score engine = optimaru::to_engine_score(fold, score);
    check(engine == Score{-2, -3e9 - 45}, "to_engine_score folds medium into soft");
    check(optimaru::from_engine_score(fold, engine) == score, "from_engine_score is its inverse");

    const Score firstFeasible =
            optimaru::to_engine_score_limit(fold, {0, kNoLevelFloor, kNoLevelFloor});
    check(firstFeasible == Score{0, -inf}, "a limit with no floor compares the hard level only");
    check(optimaru::to_engine_score(fold, {0, -9000000, -999999999}) >= firstFeasible &&
                  !(optimaru::to_engine_score(fold, {-1, 0, 0}) >= firstFeasible),
          "every feasible score reaches it, no infeasible one does");
    check(optimaru::to_engine_score_limit(fold, {0, kNoLevelFloor, 0}).soft == -inf &&
                  optimaru::to_engine_score_limit(fold, {0, 0, kNoLevelFloor}).soft == -inf,
          "no floor on either lower level lifts the whole soft side");
    check(optimaru::to_engine_score_limit(fold, score) == engine,
          "any other limit folds like a score");

    auto refused = [&engine](const optimaru::MediumFold& other) {
        try {
            optimaru::from_engine_score(other, engine);
        } catch (const std::logic_error&) {
            return true;
        }
        return false;
    };
    check(refused(optimaru::MediumFold::none()) &&
                  refused(optimaru::MediumFold::below_hard(1000)) &&
                  refused(optimaru::MediumFold::into_soft(1.5)) &&
                  refused(optimaru::MediumFold::into_soft(1e19)),
          "from_engine_score refuses a fold that is not into_soft with a whole-number unit");
    const HardMediumSoftScore softOnly{0, 0, -7};
    check(optimaru::from_engine_score(fold, optimaru::to_engine_score(fold, softOnly)) == softOnly,
          "... and decodes a score with no medium part");
}

// The operators a solve draws among, per shape: an operator that can do
// nothing on a shape is not registered there, since it would take the draws
// of the ones that can (RuinPool, BuiltinStrategies).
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

// A custom repair (Solver::add_repair_operator) joins the greedy one: the
// destroy-repair move and the stagnation kick draw it, it writes through the
// element index, and every step still checks against a full recompute.
// Without one the pool draws nothing (RepairPool::select).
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

// The construction portfolio (construct/construction_extension.hpp): a
// registered extension's constructions are entries 1, 2, ... after the use
// case's own (or the built-in) one; Off ignores them, Rotate spreads them over
// the starts, Best runs them all and keeps the best.
// The cheapest worker per task (one conflict left on the 6-cycle instance).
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

    // A built start (the use case constructed it before the solve): entry 0
    // is what it holds, the other entries start from it with everything unplaced.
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

        // An entry that runs until it is told to stop returns within the
        // budget, and the entries after it are skipped.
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

    // Entry 0 is never cut by the portfolio's budget, and what any entry
    // leaves unplaced is placed by the built-in construction.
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

    // The completion after an entry heeds the solve's stop request and time
    // limit (not the budget): an entry that leaves most of a large plan
    // unplaced does not cost a full scan of every position for the rest, and
    // a solve whose time runs out in the construction ends near its limit.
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

        // Through the helper: entry 1 places one city, the solve is told to
        // stop 0.2 s in, and the completion places the rest without a scan.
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

        // Through a solve with a short time limit, Rotate on start 1: entry
        // "one" places one city and the completion stops at the limit.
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

        // Through a solve with Best: the built-in entry 0 stops at the limit
        // (the entries after it are then skipped).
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

    // The built-ins told to stop: after two scanned elements the rest go
    // without a scan, into the unassigned list when the solve names one
    // (sequence), or to the first value (assignment).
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

        // The traits' pool comes first (pickup and delivery names its pool
        // only there), and without any pool the rest go to the lists in turn.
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

    // The engine's own repair places nothing into the unassigned list there, whether the traits
    // name it (pickup and delivery) or only the settings do.
    {
        // Every element on a route costs 1, one in the pool nothing: the repair would rather
        // leave them all there.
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
                      pooled.routes[0].size() + pooled.routes[1].size() ==
                              pooled.city.size() - 1,
              "a repair as a construction places nothing into the pool the traits name");

        optimaru::Settings withPool;
        withPool.unassigned_list = 1;
        cs.solve = &withPool;
        TspSolution t = buildTsp(2);
        TspCalculator tspCalculator;
        optimaru::Editor<TspSolution> tspEditor(t, tspCalculator);
        GreedyAll<TspSolution> tspRepair;
        optimaru::ConstructionPortfolio<TspSolution>::run_repair_as_construction(
                tspRepair, tspEditor, cs, 1);
        check(tspRepair.excluded == 1 && t.routes[1].empty() &&
                      t.routes[0].size() == t.city.size(),
              "... nor into the one the settings name");
    }
}

// The SISR ruin caps a string at the average length of the routes in use: idle
// vehicles do not shorten it.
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
    // Over all ten lists the average would be 2; over the one in use it is 20,
    // so the string reaches the operator's own bound of 12.
    check(longest == 12, "the string cap counts only the routes in use");

    // With a larger bound the average itself caps the string: routes of 10 and 4
    // visits among eight idle vehicles average 7 (over all ten lists, 1).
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

// The worst ruin ranks entities of equal gain by their index. Sorted by gain alone their order
// is the standard library's, and one seed gives another plan on another platform.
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

// A ruin and a repair registered as one move (Solver::add_ruin_recreate_move,
// PairedRuinRecreateMove): every draw of the move ruins with the given ruin and
// recreates with the given repair, every step checks against a full
// recompute, and neither operator joins the pools the built-in ruin and
// recreate draw from. A ruin's mean size rule (select_ruin_set_of_mean): the
// default spreads a count around the mean, SISR draws a number of strings.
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

    // A mean-sized pair through solve(), every step checked in full: SISR
    // (its default rule where the solve has no nearby lists) with the repair.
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

    // On the assignment shape: the repair works through the assignment
    // GreedyRepair, SISR falls back to its default rule.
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

    // SISR's rule with strings of at most L = 3 and a mean of 10: up to
    // 4 * 10 / (1 + 3) - 1 = 9 strings, one per route, each of at most 3.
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

// The step's move table: one draw over every single move, each entry on its
// share of all steps.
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
    auto shares = [&](Table& table, bool later) {
        std::mt19937_64 rng(7);
        std::map<std::string, double> share;
        for (int i = 0; i < draws; ++i) share[table.entries()[table.draw(rng, later)].name] += 1;
        for (auto& [name, count] : share) count /= draws;
        return share;
    };
    auto near = [](double x, double y) { return std::abs(x - y) < 0.005; };

    optimaru::Settings settings;
    settings.custom_moves.share = 0.6;
    settings.acceptance.later_stage_custom_move_share = 0.5;
    optimaru::StrategyShares<TspSolution> strategies;
    strategies.add(0.10, &a);
    strategies.add(0.0, &b);  // share 0: not in the table
    strategies.add(0.05, &b);
    check(strategies.size() == 2, "a strategy with share 0 is left out");
    // Of the 0.85 the strategies leave, 0.6 is divided 1 : 1 : 0.5 between the
    // small moves, `own` and `rare`.
    const std::vector<optimaru::UseCaseMove<TspSolution>> moves = {{&own, 1.0}, {&rare, 0.5}};
    Table table(settings, strategies, moves, small);
    check(table.entries().size() == 6, "every single move is an entry of its own");
    auto s = shares(table, false);
    const double own_share = 0.85 * 0.6 * 1.0 / 2.5, rare_share = 0.85 * 0.6 * 0.5 / 2.5;
    const double small_share = 0.85 - own_share - rare_share;
    check(near(s["a"], 0.10) && near(s["b"], 0.05), "a strategy gets its weight of all steps");
    check(near(s["own"], own_share) && near(s["rare"], rare_share),
          "a use-case move gets its weight's part of the use-case share");
    check(near(s["relocate"], small_share * 0.75) && near(s["twoOpt"], small_share * 0.25),
          "the small moves divide the steps left by their weights");
    s = shares(table, true);
    check(near(s["own"], own_share / 2) && near(s["a"], 0.10),
          "a later stage scales the use-case moves' shares and no other");

    optimaru::StrategyShares<TspSolution> crowded;
    crowded.add(1.5, &a);
    crowded.add(0.5, &b);
    Table full(settings, crowded, moves, small);
    s = shares(full, false);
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
    optimaru::Settings fine, nanWeight, hugeWeights, nanShare, infLater, nanAdaptation;
    infLater.acceptance.later_stage_custom_move_share = INFINITY;
    nanWeight.strategies.descent_weight = std::nan("");
    hugeWeights.strategies.descent_weight = 1e308;
    hugeWeights.strategies.ruin_recreate_weight = 1e308;
    nanShare.custom_moves.share = std::nan("");
    nanAdaptation.move_selection.adaptation = std::nan("");
    check(!refuses(fine) && refuses(nanWeight) && refuses(hugeWeights) && refuses(nanShare) &&
                  refuses(infLater) && refuses(nanAdaptation),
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
    check(single.entries().size() == 1 && single.draw(rng, false) == 0 && rng() == untouched(),
          "a table of one entry draws nothing");
    Table weightless(optimaru::Settings{}, none, {}, {{"relocate", 0.0}, {"twoOpt", 0.0}});
    check(weightless.entries().size() == 1 && weightless.entries()[0].kind == 0,
          "small moves without any weight leave the first kind, the sampler's fallback");

    // A small move the solution can never make has no share: one route has
    // no tail swap, so a solve whose only weight is the tail swap's is left
    // with the first kind, relocate; it searches, checked in full, and
    // repeats per seed.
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

    // A solve whose table learns repeats for a seed: the work it learns
    // from is counted, not timed.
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

    // A table that learns moves an entry's share by what it earns for its
    // work, within the factor, and holds the configured shares while nothing
    // gains. Same draws, same shares: no clock is read.
    auto learned = [&](double adaptation) {
        optimaru::Settings adaptive;
        adaptive.move_selection.adaptation = adaptation;
        Table t(adaptive, none, {}, {{"relocate", 1.0}, {"twoOpt", 1.0}});
        std::mt19937_64 r(5);
        const Score low{0, -100.0}, high{0, -99.0};
        for (int i = 0; i < 20000; ++i) {
            const std::size_t e = t.draw(r, false);
            // relocate improves the current solution on every step, 2-opt never.
            t.learn(e, 2, low, low, low, e == 0 ? high : low);
        }
        return t.probability(0);
    };
    check(learned(1.0) == 0.5, "adaptation 1: the configured shares, whatever was earned");
    const double two = learned(2.0);
    // Not the full 0.8 of twice against half: the more of the work an entry
    // does, the closer its rate is to the mean it is measured against.
    check(two > 0.65 && two <= 0.8 && two == learned(2.0),
          "adaptation 2: the entry that earns is drawn more, within the factor, the same every "
          "run");
}

// GlobalConstraint::raw_source: totals a shared context keeps current,
// which the objective reads straight from the context at score time.
struct TaSourceContext final : optimaru::SharedConstraintContext {
    static constexpr const char* kKey = "ta.sources";
    std::vector<std::int64_t> counts;
    std::int64_t squares = 0;  // sum of count^2
    std::int64_t used = 0;     // units with any member
    std::int64_t scaled = 0;   // squares * scale
    std::int64_t scale = 1;
    std::int64_t squares_after = 0, used_after = 0, scaled_after = 0;  // preview_moves
    int previews = 0;
    std::uint64_t built = ~std::uint64_t{0};
    void build(const std::vector<std::vector<int>>& members_per_unit) {
        if (built == generation) return;
        built = generation;
        counts.clear();
        squares = used = 0;
        for (const auto& m : members_per_unit) {
            counts.push_back(static_cast<std::int64_t>(m.size()));
            squares += counts.back() * counts.back();
            used += counts.back() > 0 ? 1 : 0;
        }
        scaled = squares * scale;
    }
    bool hears_member_changes() const override { return true; }
    void on_member_changed(int unit, int, bool joined) override {
        const std::int64_t before = counts[unit];
        counts[unit] += joined ? 1 : -1;
        squares += counts[unit] * counts[unit] - before * before;
        used += (counts[unit] > 0 ? 1 : 0) - (before > 0 ? 1 : 0);
        scaled = squares * scale;
    }
    void preview_moves(const optimaru::EntityMove* moves, int count) override {
        ++previews;
        std::vector<std::int64_t> after = counts;
        for (int i = 0; i < count; ++i) {
            if (moves[i].from_unit >= 0) --after[moves[i].from_unit];
            if (moves[i].to_unit >= 0) ++after[moves[i].to_unit];
        }
        squares_after = used_after = 0;
        for (const std::int64_t load : after) {
            squares_after += load * load;
            used_after += load > 0 ? 1 : 0;
        }
        scaled_after = squares_after * scale;
    }
    const std::int64_t& after(std::int64_t TaSourceContext::* term) const {
        return term == &TaSourceContext::squares ? squares_after
               : term == &TaSourceContext::used  ? used_after
                                                 : scaled_after;
    }
};

struct TaSourced final : optimaru::GlobalConstraint<TaskAssignment> {
    using Term = std::int64_t TaSourceContext::*;
    TaSourced(std::string name, double weight, optimaru::Level level, Term term, std::int64_t sign,
              bool sourced, std::int64_t scale = 1)
        : GlobalConstraint(std::move(name), weight, level),
          term(term),
          sign(sign),
          sourced(sourced),
          scale(scale) {}
    Term term;
    std::int64_t sign;
    bool sourced;
    std::int64_t scale;
    bool previewed = true;  // raw_source() names the previewed value as well
    TaSourceContext* context = nullptr;
    const char* shared_context_key() const override { return TaSourceContext::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        auto made = std::make_unique<TaSourceContext>();
        made->scale = scale;
        return made;
    }
    void bind_shared_context(optimaru::SharedConstraintContext& shared) override {
        context = static_cast<TaSourceContext*>(&shared);
    }
    bool notified_through_context() const override { return true; }
    void reset(const TaskAssignment&,
               const std::vector<std::vector<int>>& members_per_unit) override {
        context->build(members_per_unit);
    }
    void on_unit_changed(const TaskAssignment&, int, const std::vector<int>&) override {}
    double cost() const override { return static_cast<double>(sign * (context->*term)); }
    RawSource raw_source() const override {
        if (!sourced) return {};
        return {&(context->*term), sign, previewed ? &context->after(term) : nullptr};
    }
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const TaskAssignment& s, int entity, int from,
                               int to) const override {
        const optimaru::EntityMove move{entity, from, to};
        return batch_preview_cost(s, &move, 1);
    }
    bool supports_batch_preview() const override { return true; }
    double batch_preview_cost(const TaskAssignment&, const optimaru::EntityMove* moves,
                              int count) const override {
        context->preview_moves(moves, count);
        return static_cast<double>(sign * context->after(term));
    }
};

// The same globals with and without their raw sources, on one walk: the
// scores must be equal exactly, whichever path the sourced objective takes.
struct TaSourceSpec {
    double weight;
    optimaru::Level level;
    TaSourced::Term term;
    std::int64_t sign;
    double exponent;
    bool unsourced = false;  // no raw source on either side
    bool asked = false;      // a source without a previewed value
};

bool sourcedScoresAgree(const std::vector<TaSourceSpec>& specs, std::int64_t scale,
                        std::uint64_t seed, const char* label) {
    TaskAssignment a = buildTaskInstance();
    for (int t = 0; t < 6; ++t) a.assignment[t] = t % 4;
    TaskAssignment b = a;
    optimaru::DecomposedObjective<TaskAssignment> plain;
    optimaru::DecomposedObjective<TaskAssignment> sourced;
    for (const TaSourceSpec& spec : specs) {
        for (const bool with_source : {false, true}) {
            auto made =
                    std::make_unique<TaSourced>("s", spec.weight, spec.level, spec.term, spec.sign,
                                                with_source && !spec.unsourced, scale);
            made->exponent = spec.exponent;
            made->previewed = !spec.asked;
            (with_source ? sourced : plain)
                    .add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(
                            std::move(made)));
        }
    }
    plain.rebuild(a);
    sourced.rebuild(b);
    auto set = [&](int task, int value) {
        plain.before_assign(task);
        a.assignment[task] = value;
        plain.after_assign(task);
        sourced.before_assign(task);
        b.assignment[task] = value;
        sourced.after_assign(task);
    };
    std::mt19937_64 rng(seed);
    bool agrees = plain.score() == sourced.score();
    // A change and a pair of changes priced before they are made: the same on
    // both sides, and what the score is afterwards.
    bool previews = true;
    auto preview = [&] {
        const int first = static_cast<int>(rng() % 6);
        const int second = (first + 1 + static_cast<int>(rng() % 5)) % 6;
        const optimaru::EntityChange changes[2] = {{first, static_cast<int>(rng() % 5) - 1},
                                                   {second, static_cast<int>(rng() % 5) - 1}};
        for (const int count : {1, 2}) {
            Score x, y;
            previews &= count == 1 ? plain.preview_change(first, changes[0].value, x) &&
                                             sourced.preview_change(first, changes[0].value, y)
                                   : plain.preview_batch(changes, 2, x) &&
                                             sourced.preview_batch(changes, 2, y);
            const int was[2] = {a.assignment[first], a.assignment[second]};
            for (int i = 0; i < count; ++i) set(changes[i].entity, changes[i].value);
            previews &= x == y && x == sourced.score();
            for (int i = 0; i < count; ++i) set(changes[i].entity, was[i]);
        }
    };
    for (int step = 0; step < 400; ++step) {
        const int task = static_cast<int>(rng() % 6);
        set(task, (rng() % 6 == 0) ? -1 : static_cast<int>(rng() % 4));
        // A move tried and rolled back now and then, as the search does.
        if (step % 7 == 0) {
            const int was = a.assignment[task];
            plain.begin_trial();
            sourced.begin_trial();
            set(task, (was + 1 + static_cast<int>(rng() % 3)) % 4);
            if (!(plain.score() == sourced.score())) agrees = false;
            plain.begin_rollback();
            sourced.begin_rollback();
            set(task, was);
            plain.end_trial(false);
            sourced.end_trial(false);
        }
        if (!(plain.score() == sourced.score())) agrees = false;
        preview();
    }
    check(agrees, label);
    check(previews, std::string(label) + " (previews)");
    return agrees;
}

void testRawSource() {
    std::printf("== GlobalConstraint::raw_source ==\n");
    using optimaru::Level;
    const TaSourced::Term squares = &TaSourceContext::squares;
    const TaSourced::Term used = &TaSourceContext::used;
    const TaSourced::Term scaled = &TaSourceContext::scaled;
    // Whole weights, no shaping: the integer sum of the values.
    sourcedScoresAgree({{3.0, Level::Hard, used, 1, 1.0},
                        {2.0, Level::Soft, squares, 1, 1.0},
                        {5.0, Level::Soft, used, -1, 1.0}},
                       1, 1, "whole weights: the sourced score equals the per-global one");
    // A shaped term and a fractional weight: each source refreshed alone.
    sourcedScoresAgree({{3.0, Level::Hard, used, 1, 1.0},
                        {2.0, Level::Soft, squares, 1, 2.0},
                        {0.25, Level::Soft, used, -1, 1.0}},
                       1, 2, "shaped and fractional weights: equal too");
    // Values past 2^31 leave the integer sum for the per-source one and
    // come back to it: equal on both.
    sourcedScoresAgree({{1.0, Level::Hard, used, 1, 1.0}, {3.0, Level::Soft, scaled, 1, 1.0}},
                       std::int64_t{1} << 29, 3, "large values: equal through both paths");

    // Sources next to a global without one: whole contributions on both
    // sides, then a fractional one that sends the score to the ordered sum.
    sourcedScoresAgree({{3.0, Level::Hard, used, 1, 1.0},
                        {2.0, Level::Soft, squares, 1, 1.0},
                        {4.0, Level::Soft, used, 1, 1.0, true}},
                       1, 4, "a global without a source next to the sources: equal");
    sourcedScoresAgree({{3.0, Level::Hard, used, 1, 1.0},
                        {2.0, Level::Soft, squares, 1, 1.0},
                        {0.3, Level::Soft, squares, 1, 1.0, true}},
                       1, 5, "... and with a fractional one: equal");
    // A source that names no previewed value is asked for its own preview.
    sourcedScoresAgree({{3.0, Level::Hard, used, -1, 1.0, false, true},
                        {2.0, Level::Soft, squares, 1, 1.0},
                        {5.0, Level::Soft, used, -1, 1.0, false, true}},
                       1, 6, "a source without a previewed value next to the others: equal");

    // shared_context: the context the globals share, or none.
    TaskAssignment s = buildTaskInstance();
    for (int t = 0; t < 6; ++t) s.assignment[t] = t % 4;
    optimaru::DecomposedObjective<TaskAssignment> calc;
    auto made = std::make_unique<TaSourced>("s", 1.0, Level::Soft, squares, 1, true);
    TaSourced& kept = *made;
    calc.add(std::unique_ptr<optimaru::GlobalConstraint<TaskAssignment>>(std::move(made)));
    calc.rebuild(s);
    check(calc.shared_context<TaSourceContext>() == kept.context && kept.context != nullptr,
          "shared_context finds the context its key names");
    check(calc.shared_context<TaResetOnceLoads>() == nullptr,
          "and nothing for a key no global uses");

    // One call to the context prices a preview, however many globals read it.
    {
        optimaru::DecomposedObjective<TaskAssignment> two;
        two.emplace<TaSourced>("a", 1.0, Level::Hard, used, 1, true);
        two.emplace<TaSourced>("b", 1.0, Level::Soft, squares, 1, true);
        two.rebuild(s);
        TaSourceContext& context = *two.shared_context<TaSourceContext>();
        context.previews = 0;
        Score out;
#ifdef NDEBUG
        const int calls = 1;
#else
        const int calls = 3;  // an assert compares both globals' own previews
#endif
        check(two.preview_change(0, 1, out) && out == Score{-4, -12.0} && context.previews == calls,
              "a preview asks the context once");
    }

    // A sign other than 1 or -1 is refused at reset.
    struct BadSign final : optimaru::GlobalConstraint<TaskAssignment> {
        BadSign() : GlobalConstraint("bad", 1.0, optimaru::Level::Soft) {}
        std::int64_t value = 0;
        void reset(const TaskAssignment&, const std::vector<std::vector<int>>&) override {}
        void on_unit_changed(const TaskAssignment&, int, const std::vector<int>&) override {}
        double cost() const override { return 0.0; }
        RawSource raw_source() const override { return {&value, 2}; }
    };
    optimaru::DecomposedObjective<TaskAssignment> bad;
    bad.emplace<BadSign>();
    bool refused = false;
    try {
        bad.rebuild(s);
    } catch (const std::logic_error&) {
        refused = true;
    }
    check(refused, "a raw_source sign of 2 is refused");
    // So is a previewed value that no context works out.
    struct NoContext final : optimaru::GlobalConstraint<TaskAssignment> {
        NoContext() : GlobalConstraint("alone", 1.0, optimaru::Level::Soft) {}
        std::int64_t value = 0;
        void reset(const TaskAssignment&, const std::vector<std::vector<int>>&) override {}
        void on_unit_changed(const TaskAssignment&, int, const std::vector<int>&) override {}
        double cost() const override { return 0.0; }
        RawSource raw_source() const override { return {&value, 1, &value}; }
    };
    optimaru::DecomposedObjective<TaskAssignment> alone;
    alone.emplace<NoContext>();
    refused = false;
    try {
        alone.rebuild(s);
    } catch (const std::logic_error&) {
        refused = true;
    }
    check(refused, "a previewed value without a shared context is refused");
    std::printf("\n");
}

}  // namespace

// unfairness: the rounding to six significant figures and running sums against a recompute.
void testFairness() {
    std::printf("== unfairness ==\n");
    using optimaru::unfairness;
    using optimaru::unfairnessFromAggregates;
    check(unfairnessFromAggregates(0, 0, 0) == 0.0, "no items is perfectly fair");
    check(unfairness(std::vector<int>{5}) == 0.0, "one item is perfectly fair");
    check(unfairness(std::vector<int>{4, 4, 4}) == 0.0, "an even load is perfectly fair");
    // sqrt(1 + 4 + 9 - 36 / 3) = sqrt(2), rounded to 6 significant figures.
    check(unfairness(std::vector<int>{1, 2, 3}) == 1.41421, "{1,2,3} gives 1.41421");
    check(unfairnessFromAggregates(6, 14, 3) == 1.41421, "the sums give what the list gives");
    check(unfairness(std::vector<long>{11, 11, 10, 10, 10, 10, 10}) == 1.19523,
          "{11,11,10,10,10,10,10} gives sqrt(10/7) = 1.19523");
    // Six significant figures above the point too: sqrt(500000^2 / 2) = 353553.39.
    check(unfairness(std::vector<std::int64_t>{0, 500000}) == 353553.0,
          "large loads keep six significant figures");
    check(unfairness(std::vector<std::int64_t>{0, 1}) == 0.707107, "{0,1} gives 0.707107");
    // A running total reaches the same double as a recompute.
    std::mt19937_64 rng(9);
    std::vector<int> loads(7, 0);
    std::int64_t sum = 0;
    std::int64_t sumOfSquares = 0;
    bool same = true;
    for (int step = 0; step < 500; ++step) {
        const std::size_t item = static_cast<std::size_t>(rng() % loads.size());
        const int change = rng() % 2 == 0 ? 1 : -1;
        if (loads[item] + change < 0) continue;
        sum += change;
        sumOfSquares += 2 * static_cast<std::int64_t>(loads[item]) * change + 1;
        loads[item] += change;
        same = same &&
               unfairnessFromAggregates(sum, sumOfSquares, static_cast<int>(loads.size())) ==
                       unfairness(loads);
    }
    check(same, "500 running updates match a recompute");
}

// RunRows: the run cost kept from change() equals every row priced from
// scratch, a count that stays above 0 costs nothing, and the start a run
// cost receives is the run's first position.
void testRunRows() {
    std::printf("== RunRows ==\n");
    optimaru::RunRows runs;
    runs.reset(3, 10);
    // Length 4 or more charged by its length; a run reaching the last
    // position charged double, so a wrong start shows.
    const auto cost = [&](int start, int length) -> std::int64_t {
        const std::int64_t base = length >= 4 ? length : 0;
        return start + length == runs.positions() ? 2 * base : base;
    };
    std::int64_t total = 0;
    total += runs.change(0, 2, +1, cost);
    total += runs.change(0, 3, +1, cost);
    total += runs.change(0, 5, +1, cost);
    check(total == 0, "three scattered positions cost nothing");
    total += runs.change(0, 4, +1, cost);
    check(total == 4, "filling the gap merges 2..5 into one run of 4");
    check(runs.change(0, 4, +1, cost) == 0,
          "a second member on an occupied position costs nothing");
    total += runs.change(0, 4, -1, cost);
    total += runs.change(0, 4, -1, cost);
    check(total == 0, "emptying it splits the run again");
    for (int position = 6; position < 10; ++position) total += runs.change(0, position, +1, cost);
    check(total == 10, "the run 5..9 reaches the last position and is charged double");

    std::mt19937_64 rng(13);
    runs.reset(4, 12);
    total = 0;
    int mismatches = 0;
    int flips = 0;
    for (int step = 0; step < 3000; ++step) {
        const int row = static_cast<int>(rng() % 4);
        const int position = static_cast<int>(rng() % 12);
        const int delta = runs.count(row, position) > 0 && rng() % 5 < 3 ? -1 : +1;
        const bool flips_now =
                (runs.count(row, position) > 0) != (runs.count(row, position) + delta > 0);
        flips += flips_now ? 1 : 0;
        total += runs.change(row, position, delta, cost);
        std::int64_t fresh = 0;
        for (int r = 0; r < 4; ++r) fresh += runs.rowCost(r, cost);
        if (fresh != total) ++mismatches;
    }
    // Each member holds one position of its row or none, and moves between them.
    optimaru::RunRows moves;
    moves.reset(4, 12);
    std::vector<int> held(24, -1);
    int previewMismatches = 0;
    int bothFlip = 0;
    for (int step = 0; step < 3000; ++step) {
        const int member = static_cast<int>(rng() % held.size());
        const int row = member % 4;
        const int from = held[member];
        const int to = static_cast<int>(rng() % 13) - 1;
        if (from >= 0 && to >= 0 && from != to && moves.count(row, from) == 1 &&
            moves.count(row, to) == 0) {
            ++bothFlip;
        }
        const std::int64_t previewed = moves.preview_move(row, from, to, cost);
        std::int64_t applied = 0;
        if (from >= 0) applied += moves.change(row, from, -1, cost);
        if (to >= 0) applied += moves.change(row, to, +1, cost);
        if (previewed != applied) ++previewMismatches;
        held[member] = to;
    }
    check(previewMismatches == 0, "3000 previewed moves cost what the leave and the join then do");
    check(bothFlip > 500, "many of them empty one position and fill another");
    check(flips > 500, "the walk turns positions occupied and empty");
    check(mismatches == 0, "3000 changes keep the total of every row priced from scratch");
    optimaru::RunRows filled;
    filled.reset(4, 12);
    for (int r = 0; r < 4; ++r)
        for (int position = 0; position < 12; ++position)
            filled.add(r, position, runs.count(r, position));
    std::int64_t refilled = 0;
    for (int r = 0; r < 4; ++r) refilled += filled.rowCost(r, cost);
    check(refilled == total, "rows filled with add() price like the walk's total");
    std::printf("\n");
}

// OccupancyGrid: the pair total kept from joins and leaves equals the overlap
// summed over every pair of members in one row, and a run is clipped to the
// grid.
void testOccupancyGrid() {
    std::printf("== OccupancyGrid ==\n");
    struct Member {
        int row = 0;
        int first = 0;
        int end = 0;
        bool in = false;
    };
    optimaru::OccupancyGrid grid;
    grid.reset(3, 12);
    std::vector<Member> members(16);
    std::mt19937_64 rng(5);
    std::int64_t total = 0;
    int mismatches = 0;
    for (int step = 0; step < 4000; ++step) {
        Member& m = members[rng() % members.size()];
        if (m.in) {
            total -= grid.leave(m.row, m.first, m.end);
            m.in = false;
        } else {
            m.row = static_cast<int>(rng() % 3);
            m.first = static_cast<int>(rng() % 12);
            m.end = m.first + 1 + static_cast<int>(rng() % 4);
            if (m.end > 12) m.end = 12;
            total += grid.join(m.row, m.first, m.end);
            m.in = true;
        }
        std::int64_t pairs = 0;
        for (std::size_t a = 0; a < members.size(); ++a) {
            for (std::size_t b = a + 1; b < members.size(); ++b) {
                const Member& x = members[a];
                const Member& y = members[b];
                if (!x.in || !y.in || x.row != y.row) continue;
                pairs += std::max(0, std::min(x.end, y.end) - std::max(x.first, y.first));
            }
        }
        if (pairs != total) ++mismatches;
    }
    check(mismatches == 0, "4000 joins and leaves keep the pair total");

    optimaru::OccupancyGrid clipped;
    clipped.reset(1, 4);
    check(clipped.join(0, -2, 2) == 0 && clipped.count(0, 0) == 1 && clipped.count(0, 1) == 1,
          "a run starting before the grid covers its first cells");
    check(clipped.join(0, 1, 9) == 1 && clipped.count(0, 3) == 1,
          "a run ending past the grid covers its last cells");
    check(clipped.sum(0, 0, 4) == 5 && clipped.leave(0, 1, 9) == 1 && clipped.sum(0, 0, 4) == 2,
          "a leave mirrors its join");
    check(clipped.join(0, 5, 9) == 0 && clipped.join(0, -6, 0) == 0 && clipped.sum(0, 0, 4) == 2 &&
                  clipped.leave(0, 5, 9) == 0,
          "a run wholly outside the grid covers nothing");
    std::printf("\n");
}

int main() {
    const Score optimum = bruteForceOptimum(buildTaskInstance());
    const Score separableOptimum = bruteForceOptimum(buildSeparableInstance());
    testAcceptors(separableOptimum, optimum);
    testTerminations(optimum);
    testTimeLimitFromStartedAt();
    testEnvironmentMode();
    testMultiStartAndFfd(optimum);
    testListVariable();
    testPinnedEntities();
    testRouletteWheelSelector();
    testCustomMoveProbability();
    testMoveExtension();
    testScoresAgree();
    testFailingCustomMoveCostsNoSteps();
    testLnsEscapesLocalOptimum(optimum);
    testStallWatch();
    testHistoryStages();
    testOperatorPools();
    testCustomRepair();
    testConstructionPortfolio();
    testSisrStringCap();
    testWorstRuinTies();
    testPairedRuinRecreateMove();
    testMoveTable();
    testHistoryGrowth(separableOptimum);
    testHistoryGrowthOnAWarmStart(optimum);
    testPortableDraws();
    testCustomStopCriterion();
    testUniqueIds();
    testNothingPlaced();
    testCustomConstruction();
    testNearbyAndLnsOnRandomTsp();
    testNearbyListsOnALine();
    testKicksOnTours();
    testHistoryGrowthOnRandomTsp();
    testClosingDescent();
    testCustomMoveShareInLaterStages();
    testExpandedMoves();
    testDecomposedDeltaCalculator();
    testMemberChangeGlobalConstraint();
    testMemberMovedHook();
    testContextHearsMemberChanges();
    testRawSource();
    testContextGlobalConstraint();
    testOccupancyGrid();
    testRunRows();
    testFairness();
    testWeightZeroIsLeftOutOfTheMoves();
    testDecomposedListPreviews();
    testDecomposedPiecewisePreviews();
    testConstraintAssembly();
    testSolverConfig();
    testAcceptanceConfig();
    testStallStepLimitAndRequestStop();
    testHardMediumSoftScore();

    if (failures == 0) {
        std::printf("\nAll engine tests PASSED.\n");
        return 0;
    }
    std::printf("\n%d engine test(s) FAILED.\n", failures);
    return 1;
}
