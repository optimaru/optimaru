// Tests of the acceptance rules and of what restarts them: hard prices, the stall watch, growing
// histories and the closing descent.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/score/levels.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/accept/hard_price.hpp"
#include "optimaru/solver_config.hpp"
#include "fixtures.hpp"

using namespace engine_test;

namespace {

// A solution type whose medium level folds into soft at 10^9 (used in testAcceptanceConfig).
struct FoldedToy {};

}  // namespace

template <>
struct optimaru::MediumFoldOf<FoldedToy> {
    static constexpr optimaru::MediumFold value = optimaru::MediumFold::into_soft(1e9);
};

namespace {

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
    // With real local optima simulated annealing must still reach the optimum.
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
    // Stages restart the acceptor; the solve must still return its best solution with a consistent
    // score, the same for the same seed. Only the step limit binds, so the run is the same on every
    // machine.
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

// The price of a hard point (AcceptanceSettings::adaptive_penalty).
void testHardPrice() {
    using optimaru::HardPrice;
    HardPrice price;
    check(!price.on() && price.priced({-2, -5.0}) == Score{-2, -5.0},
          "hard price: off, a score stays as it is");
    check(!price.report({-1, -30.0}, -30.0, 10) && !price.on(),
          "... and an infeasible candidate leaves it off");
    check(!price.report({0, -1e9 - 30.0}, -30.0, 10) && !price.on(),
          "... and so does one with a medium cost");
    check(price.report({0, -30.0}, -30.0, 10) && price.price() == 3.0,
          "... until the first feasible one, at the usual price");
    check(price.priced({-2, -5.0}) == Score{0, -11.0}, "a hard point costs the price in soft ones");
    // A window of infeasible candidates raises the price once, a feasible one lowers it once.
    for (int i = 0; i + 1 < HardPrice::kWindow; ++i) price.report({-1, 0.0}, 0.0, 10);
    check(price.price() == 3.0, "the price holds within a window");
    check(!price.report({-1, 0.0}, 0.0, 10) && price.price() == 3.0 * HardPrice::kRaise,
          "... and rises after one of infeasible candidates");
    const double raised = price.price();
    for (int i = 0; i < HardPrice::kWindow; ++i) price.report({0, 0.0}, 0.0, 10);
    check(price.price() == raised * HardPrice::kLower, "... and falls after one of feasible ones");
    for (int i = 0; i < 1000 * HardPrice::kWindow; ++i) price.report({0, 0.0}, 0.0, 10);
    check(price.on() && price.price() >= HardPrice::kLeast, "... but never to 0");
    for (int i = 0; i < 1000 * HardPrice::kWindow; ++i) price.report({-1, 0.0}, 0.0, 10);
    check(price.price() == 3.0 * HardPrice::kMost, "... nor without end");
    HardPrice free;
    check(free.report({0, 0.0}, 0.0, 10) && free.on(), "a start at soft 0 still has a price");
}

// StallWatch on its own: a run is judged by its own best, and by how long it is given.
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

    // Every best of a run's own puts the stall off, so a run that starts far below the solve's best
    // has time to climb.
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

// HistoryStages on its own. Times are fractions of the solve.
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
        // Without kicks a stage starts when the search has converged and the next one fits. The
        // stages took 0.1, 0.2 and 0.4; a fourth would cost 0.8 and does not fit after 0.7.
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
        // A stall before any new best ends the stages: the search began at a local optimum.
        optimaru::HistoryStages warm = stagesOf(400, 2.0);
        check(!warm.on_converged(0.1, true) && !warm.enabled(),
              "a stall with nothing better than the start found: no stage, and none later");
        warm.on_new_best(0.2);
        check(!warm.enabled(), "a new best after that does not bring them back");
    }
    {
        // With kicks a stage waits until no new best has come for four times its expected length.
        optimaru::HistoryStages stages = stagesOf(400, 2.0);
        stages.on_new_best(0.05);
        check(!stages.on_converged(0.05, false), "kicks on: not due right after a new best");
        check(!stages.on_converged(0.44, false) && stages.on_converged(0.46, false),
              "due once the stall is four times the next stage's cost (0.4 of 0.1)");
    }
    {
        // A factor close to 1 still lengthens a short history. At the cap a stage restarts with the
        // same length and cost.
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
        // That stage took 0.4. One of the same cost fits after 0.5, a doubled one does not.
        check(capped.on_converged(0.5, true),
              "at the cap the next stage costs what the last did (0.5 + 0.4 <= 1)");
        capped.start_next(0.5);
        check(capped.history() == cap, "and has the same length");
        check(!capped.on_converged(0.9, true), "which no longer fits after 0.9");
        check(stagesOf(cap * 4, 2.0).history() == cap, "a configured history above the cap is cut");
    }
}

// A search that starts at a local optimum, like a warm start from a solved solution. A stage
// loosens nothing there, so the stages must end and leave the stalls to the kicks.
void testHistoryGrowthOnAWarmStart(const Score& optimum) {
    std::printf("== late acceptance: history growth on a warm start ==\n");
    // Late acceptance alone stops short of the optimum: that is the start.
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
    // Ten seeds: whether a single one reaches the optimum is a coin toss.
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

// With a history of one entry and no kicks, late acceptance is a hill climber that stops at the
// first local optimum. With history_growth it restarts with longer histories, so a shorter tour
// under the same step limit means the stages worked.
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

    // Only late acceptance has stages: another rule, or a caller's acceptor, searches the same with
    // and without the factor.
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

// AcceptanceSettings::closing_descent. The history is far too long for the step limit, so late
// acceptance is still walking down when the solve ends.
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
    // The same search up to there, then a descent in which no step is worse than the best.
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

    // Only late acceptance has it: another rule, or a caller's acceptor, searches the same with and
    // without it.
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

    // Going back to the best solution keeps every table in step with it, which the kicks and nearby
    // moves after it read.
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

struct AcceptingConfig : optimaru::SolverConfigBase<Score>, optimaru::AcceptanceConfig {};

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
                "acceptance.simulated_annealing_temperature_fraction must be finite and > 0";
        check(refusal(AcceptingConfig{}).empty(), "check_config accepts the defaults");
        check(refusal(tabu) == "acceptance.entity_tabu_size must be >= 0" &&
                      refusal(interval) ==
                              "acceptance.step_counting_hill_climbing_size must be positive",
              "check_config: a negative tabu tenure, a zero recount interval");
        check(refusal(zero) == fractionWords && refusal(fraction) == fractionWords &&
                      refusal(temperature) ==
                              "acceptance.simulated_annealing_starting_temperature must be finite "
                              "and >= 0" &&
                      refusal(step) ==
                              "acceptance.great_deluge_water_level_step must be finite and >= 0",
              "check_config: a fraction, a temperature or a step that is not finite or too low");
        check(refusal(start) == "acceptance.record_to_record_start_gap must be finite and >= 0" &&
                      refusal(end) == "acceptance.record_to_record_end_gap must be finite and >= 0",
              "check_config: each record-to-record gap, by its name");
    }
    // The automatic starting temperature: hard 0, a fraction of the start's soft magnitude, at
    // least 1.
    check(optimaru::automatic_start_temperature(-250.0, 0.01) == Score{0, 2.5} &&
                  optimaru::automatic_start_temperature(400.0, 0.5) == Score{0, 200.0} &&
                  optimaru::automatic_start_temperature(-40.0, 0.01) == Score{0, 1.0},
          "automatic_start_temperature");
    // Only of the soft level: three unassigned units on a medium level folded at 10^9 must not set
    // it.
    check(optimaru::unfolded_soft<FoldedToy>(Score{0, -3e9 - 250.0}) == -250.0 &&
                  optimaru::unfolded_soft<FoldedToy>(Score{0, -250.0}) == -250.0 &&
                  optimaru::unfolded_soft<TaskAssignment>(Score{0, -3e9 - 250.0}) == -3e9 - 250.0,
          "unfolded_soft drops a medium level folded into the soft, and nothing else");
    // A soft level of a whole medium unit or more cannot be told from the packed number and loses
    // its units: a lower temperature, never none.
    check(optimaru::unfolded_soft<FoldedToy>(Score{0, -3e9 - 2e9 - 250.0}) == -250.0,
          "... a soft level beyond the unit comes back without its whole units");
}

}  // namespace

int main() {
    const Score optimum = bruteForceOptimum(buildTaskInstance());
    const Score separableOptimum = bruteForceOptimum(buildSeparableInstance());
    testAcceptors(separableOptimum, optimum);
    testHardPrice();
    testStallWatch();
    testHistoryStages();
    testHistoryGrowth(separableOptimum);
    testHistoryGrowthOnAWarmStart(optimum);
    testHistoryGrowthOnRandomTsp();
    testClosingDescent();
    testAcceptanceConfig();
    std::printf("%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures,
                failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
