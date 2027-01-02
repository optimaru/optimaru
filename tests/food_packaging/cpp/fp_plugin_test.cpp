// Tests of the constraint components and the assembly (fp/constraints.hpp).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "fp/constraints.hpp"
#include "fp/model/demo_data.hpp"
#include "fp/model/domain.hpp"
#include "fp/score/calculation/score_calculator.hpp"
#include "fp/solver.hpp"
#include "fp_fixtures.hpp"
#include "fp_reference.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/testing/check.hpp"

using namespace fp;
using namespace fp_test;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;
using optimaru::testing::throwsInvalid;

bool sameScore(const Score& a, const Score& b) {
    return a.hard == b.hard && a.medium == b.medium && a.soft == b.soft;
}

Score scoreWith(DecomposedCalculator& calculator, PackagingSchedule& s) {
    ScoreCalculator::prepare(s);  // idempotent; the components require it
    calculator.rebuild(s);
    return fromEngineScore(calculator.score());
}

// Spreads the jobs over the lines at random. A share of `poolRate` goes to the unassigned pool and
// another into no list at all, which is unassigned too.
void randomizeLists(PackagingSchedule& s, std::mt19937_64& rng, double poolRate) {
    const int jobCount = static_cast<int>(s.jobs.size());
    for (Line& line : s.lines) line.jobs.clear();
    s.unassignedJobs.clear();
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    for (int j = 0; j < jobCount; ++j) {
        const double roll = unit(rng);
        if (roll < poolRate) {
            s.unassignedJobs.push_back(j);
            continue;
        }
        if (roll < 2 * poolRate) continue;  // in no list at all
        s.lines[rng() % s.lines.size()].jobs.push_back(j);
    }
}

void verifyAssemblyParity() {
    std::printf("== (a) Default assembly == the reference, which uses no component ==\n");
    PackagingSchedule s = generateDemoData(/*lines*/ 4, /*jobs*/ 30);
    ScoreCalculator::prepare(s);

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);

    std::mt19937_64 rng(99);
    int mismatches = 0;
    const int rounds = 200;
    for (int round = 0; round < rounds; ++round) {
        randomizeLists(s, rng, /*poolRate*/ 0.10);
        const Score plugin = scoreWith(calculator, s);
        const Score recomputed = reference::score(s);
        if (!sameScore(plugin, recomputed)) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @round %d: plugin=%s reference=%s\n", round,
                            plugin.str().c_str(), recomputed.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(rounds) + " random list layouts score identically");
    std::printf("\n");
}

// constraint_totals() adds up to the score.
void verifyConstraintTotals() {
    std::printf("== (b) Per-component totals ==\n");
    PackagingSchedule s = generateDemoData(/*lines*/ 4, /*jobs*/ 24);
    ScoreCalculator::prepare(s);
    std::mt19937_64 rng(5);
    randomizeLists(s, rng, /*poolRate*/ 0.15);

    {
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        const Score score = scoreWith(calculator, s);
        // A medium total is in medium units: fold it to compare with the engine's score.
        double hard = 0.0;
        double soft = 0.0;
        for (const optimaru::ConstraintTotal& total : calculator.constraint_totals()) {
            if (total.level == optimaru::Level::Hard)
                hard += total.cost;
            else if (total.level == optimaru::Level::Medium)
                soft += total.cost * static_cast<double>(kMediumUnit);
            else
                soft += total.cost;
        }
        const optimaru::Score engineScore = toEngineScore(score);
        check(std::fabs(-hard - static_cast<double>(engineScore.hard)) < 1e-9 &&
                      std::fabs(-soft - engineScore.soft) < 1e-3,
              "per-constraint totals sum to the reported score");
        check(calculator.constraint_totals().size() == defaultConstraints().info().size(),
              "one total per assembled component");
    }
    std::printf("\n");
}

void verifyOverrides() {
    std::printf("== (c) Weight / level overrides ==\n");
    // One operator cleans [10, 70) on line 0 and [30, 90) on line 1: 40 minutes at once. Line 0
    // ends at 170, 100 minutes late.
    PackagingSchedule s = handSchedule(1);
    addLine(s, 0, {{PB, 10}, {PA_S, 100, BIG, 70}});
    addLine(s, 0, {{PB, 30}, {PA_S, 100}});

    {
        DecomposedCalculator calculator;
        calculator.emplace<MaxEndTimeCost>(3.0);
        const Score score = scoreWith(calculator, s);
        check(score.hard == -300, "maxEndTimeCost re-weighted to 3");
    }
    {
        // Demoted to soft: the same minutes on the soft level.
        DecomposedCalculator calculator;
        auto component = std::make_unique<MaxEndTimeCost>();
        component->level = optimaru::Level::Soft;
        calculator.add(std::move(component));
        const Score score = scoreWith(calculator, s);
        check(score.hard == 0 && score.medium == 0 && score.soft == -100,
              "maxEndTimeCost demoted to soft");
    }
    {
        // The same edit by name through the assembly.
        DecomposedCalculator calculator;
        defaultConstraints().only({"maxEndTimeCost"}).soft("maxEndTimeCost").into(calculator);
        const Score score = scoreWith(calculator, s);
        check(score.hard == 0 && score.medium == 0 && score.soft == -100,
              "only().soft(\"maxEndTimeCost\") == the by-hand demotion");
    }
    {
        // The exponent shapes each line's lateness, and the one total of the global conflict.
        DecomposedCalculator calculator;
        auto conflict = std::make_unique<OperatorCleaningConflictCost>();
        conflict->exponent = 2.0;
        calculator.add(std::move(conflict));
        const Score score = scoreWith(calculator, s);
        check(score.hard == -40 * 40, "operatorCleaningConflictCost exponent 2 squares the total");
    }
    std::printf("\n");
}

void verifyFullAssertSolve() {
    std::printf("== (d) FULL_ASSERT solve, every constraint and every move ==\n");
    PackagingSchedule s = generateDemoData(/*lines*/ 3, /*jobs*/ 12);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.step_limit = 5000;
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    config.ruin_recreate_unimproved_step_trigger = 200;
    config.ruin_recreate_polish_steps = 100;
    turnOnEveryMove(config);

    DecomposedCalculator calculator;
    everyConstraint().into(calculator);

    bool corrupted = false;
    try {
        Solver solver(config);
        solver.solve(s, calculator);
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  ScoreMismatchError: %s\n", e.what());
    }
    check(!corrupted, "FULL_ASSERT plugin solve without score corruption");
    if (!corrupted) {
        DecomposedCalculator fresh;
        everyConstraint().into(fresh);
        fresh.rebuild(s);
        check(s.score == levelScoreOf(fresh), "the reported score == a fresh assembly's");
    }
    std::printf("\n");
}

// The raw cost of one constraint: one entry per list (the lines, then the pool), or one total for a
// global.
std::vector<double> rawCosts(PackagingSchedule& schedule, const std::string& name) {
    ScoreCalculator::prepare(schedule);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(schedule);
    calculator.score();
    for (const auto& entry : calculator.constraint_costs()) {
        if (entry.name == name) return entry.unit_costs;
    }
    return {};
}

void verifyRawCostsByHand() {
    std::printf("== (e) Raw costs by hand, positive and zero ==\n");
    using Costs = std::vector<double>;
    {
        // Line 0: J0 0..200 (deadline 200), J1 200..350 (deadline 250), so 100 late.
        PackagingSchedule s = handSchedule(2);
        addLine(s, 0, {{PA_S, 200, BIG, 200}, {PA_S, 150, BIG, 250}});
        addLine(s, 1, {{PB, 100}});
        check(rawCosts(s, "maxEndTimeCost") == Costs{100.0, 0.0, 0.0},
              "maxEndTimeCost: [100, 0, pool 0] (J1 ends 350, due 250)");
    }
    {
        // J1 is due exactly when it ends.
        PackagingSchedule s = handSchedule(2);
        addLine(s, 0, {{PA_S, 200, BIG, 200}, {PA_S, 150, BIG, 350}});
        addLine(s, 1, {{PB, 100}});
        check(rawCosts(s, "maxEndTimeCost") == Costs{0.0, 0.0, 0.0},
              "maxEndTimeCost: [0, 0, 0] every job ends by its deadline");
    }
    {
        // Lines 0 and 1 share operator 0: windows [10, 70) and [30, 90) overlap 40 minutes. Line 2
        // (operator 1) cleans [5, 65) alone.
        PackagingSchedule s = handSchedule(2);
        addLine(s, 0, {{PB, 10}, {PA_S, 100}});
        addLine(s, 0, {{PB, 30}, {PA_S, 100}});
        addLine(s, 1, {{PB, 5}, {PA_S, 100}});
        check(rawCosts(s, "operatorCleaningConflictCost") == Costs{40.0},
              "operatorCleaningConflictCost: [40] overlap minutes");
    }
    {
        // The same lines, each with its own operator.
        PackagingSchedule s = handSchedule(3);
        addLine(s, 0, {{PB, 10}, {PA_S, 100}});
        addLine(s, 1, {{PB, 30}, {PA_S, 100}});
        addLine(s, 2, {{PB, 5}, {PA_S, 100}});
        check(rawCosts(s, "operatorCleaningConflictCost") == Costs{0.0},
              "operatorCleaningConflictCost: [0] no shared operator");
    }
    {
        // Ends 200 and 350 against the ideal 200 and 250: 100 minutes.
        PackagingSchedule s = handSchedule(2);
        addLine(s, 0, {{PA_S, 200, 200, BIG}, {PA_S, 150, 250, BIG}});
        addLine(s, 1, {{PB, 100, 100, BIG}});
        check(rawCosts(s, "afterIdealEndTimeCost") == Costs{100.0, 0.0, 0.0},
              "afterIdealEndTimeCost: [100, 0, pool 0]");
    }
    {
        PackagingSchedule s = handSchedule(2);
        addLine(s, 0, {{PA_S, 200, 200, BIG}, {PA_S, 150, 350, BIG}});
        addLine(s, 1, {{PB, 100, 100, BIG}});
        check(rawCosts(s, "afterIdealEndTimeCost") == Costs{0.0, 0.0, 0.0},
              "afterIdealEndTimeCost: [0, 0, 0] every job ends by its ideal "
              "time");
    }
    {
        // A job in no list (200 min) and one in the pool (50 min).
        PackagingSchedule s = handSchedule(1);
        addLine(s, 0, {{PA_S, 100}});
        addJob(s, {PA_S, 200});
        s.unassignedJobs.push_back(addJob(s, {PB, 50}));
        check(rawCosts(s, "unassignedJobsCost") == Costs{250.0},
              "unassignedJobsCost: [250] (loose 200 + pooled 50)");
    }
    {
        PackagingSchedule s = handSchedule(1);
        addLine(s, 0, {{PA_S, 100}, {PB, 50}});
        check(rawCosts(s, "unassignedJobsCost") == Costs{0.0},
              "unassignedJobsCost: [0] every job on a line");
    }
    {
        // Line 0: B 0..100, cleanup B -> A small 60, A small 160..260: 260^2 = 67600. Line 1 is
        // empty.
        PackagingSchedule s = handSchedule(2);
        addLine(s, 0, {{PB, 100}, {PA_S, 100}});
        addLine(s, 1, {});
        check(rawCosts(s, "squaredMakespanCost") == Costs{67600.0, 0.0, 0.0},
              "squaredMakespanCost: [260^2, 0, pool 0]");
    }
    {
        // Every job in the pool.
        PackagingSchedule s = handSchedule(2);
        addLine(s, 0, {});
        addLine(s, 1, {});
        s.unassignedJobs.push_back(addJob(s, {PB, 100}));
        check(rawCosts(s, "squaredMakespanCost") == Costs{0.0, 0.0, 0.0},
              "squaredMakespanCost: [0, 0, 0] with empty lines");
    }
    std::printf("\n");
}

// The catalog of the default assembly holds the components' constants, and its guards on level and
// weight hold.
void verifyCatalog() {
    std::printf("== (f) Catalog and guards ==\n");
    using optimaru::Level;
    const auto rows = defaultConstraints().info();
    const auto rowIs = [&](const char* name, Level level, double weight, bool is_global) {
        const auto row = std::find_if(rows.begin(), rows.end(),
                                      [&](const auto& each) { return each.name == name; });
        check(row != rows.end() && row->default_level == level && row->default_weight == weight &&
                      row->level_flippable && !row->reward && row->is_global == is_global &&
                      row->default_enabled,
              std::string("info(): ") + name);
    };
    rowIs("maxEndTimeCost", Level::Hard, 1.0, false);
    rowIs("afterIdealEndTimeCost", Level::Medium, 1.0, false);
    rowIs("squaredMakespanCost", Level::Soft, 1.0, false);
    rowIs("operatorCleaningConflictCost", Level::Hard, 1.0, true);
    rowIs("unassignedJobsCost", Level::Medium, 1.0, true);
    check(!throwsInvalid([] { defaultConstraints().soft("maxEndTimeCost"); }) &&
                  !throwsInvalid([] { defaultConstraints().hard("squaredMakespanCost"); }) &&
                  !throwsInvalid([] { defaultConstraints().hard("afterIdealEndTimeCost"); }) &&
                  !throwsInvalid([] { defaultConstraints().soft("unassignedJobsCost"); }),
          "every level flips (medium to hard or soft too)");
    check(throwsInvalid([] { defaultConstraints().weight("squaredMakespanCost", -2.0); }),
          "a negative weight is refused");
    check(throwsInvalid([] { defaultConstraints().exponent("maxEndTimeCost", 0.0); }),
          "a non-positive exponent is refused");
    check(throwsInvalid([] { defaultConstraints().weight("noSuchConstraint", 2.0); }),
          "an unknown registry name is refused");
    std::printf("\n");
}

optimaru::DecomposedObjective<PackagingSchedule>::LevelScores levelsWith(
        ConstraintAssembly assembly, PackagingSchedule& schedule) {
    ScoreCalculator::prepare(schedule);
    DecomposedCalculator calculator;
    std::move(assembly).into(calculator);
    calculator.rebuild(schedule);
    calculator.score();
    return calculator.level_scores();
}

bool levelsAre(const optimaru::DecomposedObjective<PackagingSchedule>::LevelScores& levels,
               std::int64_t hard, double medium, double soft) {
    return levels.hard == hard && levels.medium == medium && levels.soft == soft;
}

void verifyMediumLevel() {
    std::printf("== (g) Medium level ==\n");
    // Line 0: J0 0..200 (ideal 200), J1 200..350 (ideal 250), so 100 minutes past the ideal end;
    // one loose 50-minute job; makespan 350^2 = 122500.
    PackagingSchedule s = handSchedule(1);
    addLine(s, 0, {{PA_S, 200, 200, BIG}, {PA_S, 150, 250, BIG}});
    addJob(s, {PB, 50});
    const Score recomputed = ScoreCalculator::score(s);
    check(sameScore(recomputed, Score{0, -150, -122500}),
          "the hand schedule: 0hard/-150medium/-122500soft");

    {
        ScoreCalculator::prepare(s);
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        calculator.rebuild(s);
        const optimaru::Score engine = calculator.score();
        check(engine.hard == 0 &&
                      engine.soft == -122500.0 - 150.0 * static_cast<double>(kMediumUnit),
              "default: medium folded into soft x 10^10");
        const optimaru::Score adapter = toEngineScore(recomputed);
        check(engine.hard == adapter.hard && engine.soft == adapter.soft,
              "default: the fold equals toEngineScore()");
        check(levelsAre(calculator.level_scores(), 0, -150.0, -122500.0),
              "levelScores() reports the unfolded levels");
    }
    check(levelsAre(levelsWith(defaultConstraints().hard("afterIdealEndTimeCost"), s), -100, -50.0,
                    -122500.0),
          "afterIdealEndTimeCost hard(): one hard unit per raw minute");
    check(levelsAre(levelsWith(defaultConstraints().soft("afterIdealEndTimeCost"), s), 0, -50.0,
                    -122600.0),
          "afterIdealEndTimeCost soft(): one soft unit per raw minute, "
          "outside the fold");
    check(levelsAre(levelsWith(defaultConstraints().weight("afterIdealEndTimeCost", 3), s), 0,
                    -350.0, -122500.0),
          "afterIdealEndTimeCost weight 3 stays in medium units");
    check(levelsAre(levelsWith(defaultConstraints().hard("unassignedJobsCost"), s), -50, -100.0,
                    -122500.0),
          "unassignedJobsCost hard(): one hard unit per raw minute");
    check(levelsAre(levelsWith(defaultConstraints().soft("unassignedJobsCost"), s), 0, -100.0,
                    -122550.0),
          "unassignedJobsCost soft(): one soft unit per raw minute, outside "
          "the fold");
    check(levelsAre(levelsWith(defaultConstraints().weight("unassignedJobsCost", 2), s), 0, -200.0,
                    -122500.0),
          "unassignedJobsCost weight 2 stays in medium units");
    check(levelsAre(levelsWith(defaultConstraints().level("squaredMakespanCost",
                                                          optimaru::Level::Medium),
                               s),
                    0, -122650.0, 0.0),
          "level(Medium): squaredMakespanCost moves onto medium");
    check(levelsAre(levelsWith(defaultConstraints()
                                       .level("squaredMakespanCost", optimaru::Level::Medium)
                                       .weight("squaredMakespanCost", 0.5),
                               s),
                    0, -61400.0, 0.0),
          "a weight on a moved constraint is in medium units");
    {
        // solve(schedule, calculator) reports the assembly's levels. One 100-minute job on one line
        // costs 100^2 = 10000 soft; with unassignedJobsCost on soft, leaving it out costs 100 soft.
        // So the job stays in the pool and its minutes are soft, not medium.
        PackagingSchedule one = handSchedule(1);
        addLine(one, 0, {});
        addJob(one, {PA_S, 100});
        Solver::Config config;
        config.time_limit = std::chrono::milliseconds(300);
        config.step_limit = 20000;
        config.seed = 1;
        DecomposedCalculator calculator;
        ConstraintAssembly{}
                .emplace<UnassignedJobsCost>()
                .emplace<SquaredMakespanCost>()
                .soft("unassignedJobsCost")
                .into(calculator);
        Solver(config).solve(one, calculator);
        check(sameScore(one.score, Score{0, 0, -100}),
              "solve() with unassignedJobsCost demoted: 0hard/0medium/-100soft "
              "(got " +
                      one.score.str() + ")");
    }
    std::printf("\n");
}

// Incremental == a fresh assembly with each medium term overridden, over relocations (to the pool
// too) and reversals.
void verifyMediumIncremental() {
    std::printf("== (h) Medium overrides: incremental == fresh ==\n");
    // `overridden`: the constraint changed (empty for the default assembly), to check that the walk
    // reaches states where it costs something.
    struct Variant {
        std::string label;
        std::string overridden;
        std::function<ConstraintAssembly()> assembly;
    };
    const std::vector<Variant> variants{
            {"default", "", [] { return defaultConstraints(); }},
            {"afterIdealEndTimeCost hard", "afterIdealEndTimeCost",
             [] { return defaultConstraints().hard("afterIdealEndTimeCost"); }},
            {"afterIdealEndTimeCost soft", "afterIdealEndTimeCost",
             [] { return defaultConstraints().soft("afterIdealEndTimeCost"); }},
            {"afterIdealEndTimeCost weight 3", "afterIdealEndTimeCost",
             [] { return defaultConstraints().weight("afterIdealEndTimeCost", 3); }},
            {"unassignedJobsCost hard", "unassignedJobsCost",
             [] { return defaultConstraints().hard("unassignedJobsCost"); }},
            {"unassignedJobsCost soft", "unassignedJobsCost",
             [] { return defaultConstraints().soft("unassignedJobsCost"); }},
            {"unassignedJobsCost weight 2", "unassignedJobsCost",
             [] { return defaultConstraints().weight("unassignedJobsCost", 2); }},
            {"squaredMakespanCost on medium", "squaredMakespanCost",
             [] {
                 return defaultConstraints().level("squaredMakespanCost", optimaru::Level::Medium);
             }},
    };
    // The raw total of `name` on the working solution.
    auto rawSum = [](const DecomposedCalculator& calculator, const std::string& name) {
        double sum = 0.0;
        for (const auto& entry : calculator.constraint_costs()) {
            if (entry.name != name) continue;
            for (const double cost : entry.unit_costs) sum += cost;
        }
        return sum;
    };
    using Descriptor = optimaru::SolutionTraits<PackagingSchedule>;
    for (const auto& variant : variants) {
        PackagingSchedule s = generateDemoData(/*lines*/ 3, /*jobs*/ 18);
        ScoreCalculator::prepare(s);
        DecomposedCalculator calculator;
        variant.assembly().into(calculator);
        optimaru::Editor<PackagingSchedule> editor(s, calculator);
        const int list_count = Descriptor::list_count(s);
        const int element_count = Descriptor::element_count(s);
        std::vector<int> list_of(element_count, -1);
        for (int l = 0; l < list_count; ++l) {
            for (int p = 0; p < Descriptor::list_size(s, l); ++p)
                list_of[Descriptor::element_at(s, l, p)] = l;
        }
        auto indexWithin = [&](int list, int element) {
            for (int p = 0; p < Descriptor::list_size(s, list); ++p) {
                if (Descriptor::element_at(s, list, p) == element) return p;
            }
            return -1;
        };
        std::mt19937_64 rng(41);
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        int mismatches = 0;
        int mediumSteps = 0;
        int overriddenSteps = 0;
        for (int step = 0; step < 800 && element_count > 0; ++step) {
            const int element = static_cast<int>(rng() % element_count);
            if (unit(rng) < 0.8) {
                const int from = list_of[element];
                if (from >= 0) editor.remove(from, indexWithin(from, element));
                const int to = static_cast<int>(rng() % list_count);
                const int position = static_cast<int>(
                        rng() % static_cast<unsigned>(Descriptor::list_size(s, to) + 1));
                editor.insert(to, position, element);
                list_of[element] = to;
            } else {
                const int list = static_cast<int>(rng() % list_count);
                const int size = Descriptor::list_size(s, list);
                if (size < 2) continue;
                int first = static_cast<int>(rng() % size);
                int last = static_cast<int>(rng() % size);
                if (first > last) std::swap(first, last);
                editor.reverse(list, first, last);
            }
            const optimaru::Score incremental = editor.score();
            DecomposedCalculator fresh;
            variant.assembly().into(fresh);
            fresh.rebuild(s);
            const optimaru::Score full = fresh.score();
            if (fresh.level_scores().medium != 0.0) ++mediumSteps;
            if (!variant.overridden.empty() && rawSum(fresh, variant.overridden) > 0.0)
                ++overriddenSteps;
            if (incremental.hard != full.hard || std::fabs(incremental.soft - full.soft) > 1e-3)
                ++mismatches;
        }
        check(mismatches == 0, variant.label + ": 800 random list moves, incremental == full");
        if (variant.overridden.empty()) {
            check(mediumSteps > 0, variant.label + ": the walk visits medium states");
        } else {
            // Count the overridden term itself: another medium constraint can keep the level
            // non-zero alone.
            check(overriddenSteps > 0, variant.label +
                                               ": the walk visits states where the overridden term "
                                               "is non-zero");
        }
    }
    std::printf("\n");
}

// on_new_best with a caller's assembly reports the levels of schedule.score. With
// squaredMakespanCost at weight 10^4 the soft total passes 10^10, which a decoded fold would split
// into medium and soft. The last new best is the returned solution, so its report must equal
// schedule.score.
void verifyPluginCallbackLevels() {
    std::printf("== (i) Plugin-path onNewBest levels == schedule.score ==\n");
    PackagingSchedule s = generateDemoData(/*lines*/ 3, /*jobs*/ 18);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(10);
    config.step_limit = 3000;
    config.seed = 5;
    std::vector<Score> reports;
    config.on_new_best = [&](std::int64_t, const Score& best) { reports.push_back(best); };

    constexpr double kWeight = 1e4;
    DecomposedCalculator calculator;
    defaultConstraints().weight("squaredMakespanCost", kWeight).into(calculator);
    Solver(config).solve(s, calculator);

    check(!reports.empty(), "onNewBest fired");
    check(s.score.soft <= -kMediumUnit, "the final soft total is 10^10 or more");
    check(!reports.empty() && reports.back() == s.score,
          "the last onNewBest score == schedule.score (" + s.score.str() + ")");
    // Folded back, the reports improve strictly in the engine's (hard, soft) order.
    bool improving = true;
    for (std::size_t i = 1; i < reports.size(); ++i)
        improving = improving && toEngineScore(reports[i - 1]) < toEngineScore(reports[i]);
    check(improving, std::to_string(reports.size()) +
                             " reports, strictly improving once folded into the engine "
                             "score");
    std::printf("\n");
}

// A copy of a default component, for add_instances(): the way the Python bindings build a repeated
// pick.
ConstraintAssembly copyOf(const std::string& name) {
    ConstraintAssembly copy = defaultConstraints();
    copy.only({name});
    return copy;
}

// Line 0: J0 0..200 (ideal 200), J1 200..350 (ideal 250); line 1 empty; a 50-minute job in the
// pool. Raw per list (line 0, line 1, pool): afterIdealEndTimeCost [100, 0, 0], squaredMakespanCost
// [350^2, 0, 0], maxEndTimeCost [0, 0, 0]; the globals unassignedJobsCost [50],
// operatorCleaningConflictCost [0].
PackagingSchedule repeatSchedule() {
    PackagingSchedule s = handSchedule(2);
    addLine(s, 0, {{PA_S, 200, 200, BIG}, {PA_S, 150, 250, BIG}});
    addLine(s, 1, {});
    s.unassignedJobs.push_back(addJob(s, {PB, 50}));
    ScoreCalculator::prepare(s);
    return s;
}

ConstraintAssembly repeatedAssembly() {
    ConstraintAssembly assembly = defaultConstraints();
    assembly.offset("squaredMakespanCost", 10000.0);
    assembly.add_instances(std::move(copyOf("squaredMakespanCost")
                                             .weight("squaredMakespanCost", 0.25)
                                             .offset("squaredMakespanCost", 40000.0)
                                             .clip("squaredMakespanCost", false)));
    // Literal copies of the hard constraints are on soft: hard refuses the literal formula with an
    // offset.
    assembly.add_instances(std::move(copyOf("maxEndTimeCost")
                                             .soft("maxEndTimeCost")
                                             .weight("maxEndTimeCost", 2.0)
                                             .offset("maxEndTimeCost", 1.0)
                                             .clip("maxEndTimeCost", false)));
    assembly.add_instances(std::move(
            copyOf("maxEndTimeCost").weight("maxEndTimeCost", 2.0).offset("maxEndTimeCost", 1.0)));
    assembly.add_instances(std::move(copyOf("afterIdealEndTimeCost")
                                             .exponent("afterIdealEndTimeCost", 2.0)
                                             .offset("afterIdealEndTimeCost", 30.0)));
    assembly.add_instances(std::move(copyOf("afterIdealEndTimeCost")
                                             .soft("afterIdealEndTimeCost")
                                             .weight("afterIdealEndTimeCost", 3.0)
                                             .offset("afterIdealEndTimeCost", -5.0)
                                             .clip("afterIdealEndTimeCost", false)));
    assembly.add_instances(std::move(copyOf("operatorCleaningConflictCost")
                                             .soft("operatorCleaningConflictCost")
                                             .weight("operatorCleaningConflictCost", 2.0)
                                             .offset("operatorCleaningConflictCost", 3.0)
                                             .clip("operatorCleaningConflictCost", false)));
    assembly.add_instances(std::move(copyOf("operatorCleaningConflictCost")
                                             .weight("operatorCleaningConflictCost", 2.0)
                                             .offset("operatorCleaningConflictCost", 3.0)));
    assembly.add_instances(std::move(copyOf("unassignedJobsCost")
                                             .soft("unassignedJobsCost")
                                             .offset("unassignedJobsCost", -10.0)));
    return assembly;
}

void verifyRepeatsAndOffsets() {
    std::printf("== (j) Repeated components, offset / clip ==\n");
    {
        PackagingSchedule s = repeatSchedule();
        ConstraintAssembly twice = copyOf("squaredMakespanCost");
        twice.add_instances(std::move(copyOf("squaredMakespanCost")
                                              .weight("squaredMakespanCost", 0.5)
                                              .exponent("squaredMakespanCost", 0.5)));
        DecomposedCalculator calculator;
        std::move(twice).into(calculator);
        calculator.rebuild(s);
        calculator.score();
        check(levelsAre(calculator.level_scores(), 0, 0.0, -(122500.0 + 0.5 * 350)),
              "makespan^2 + 0.5 x sqrt(makespan^2) per line: -122675 soft");
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 2 && entries[0].unit_costs == entries[1].unit_costs &&
                      entries[0].unit_costs == std::vector<double>{122500, 0, 0} &&
                      entries[0].scoped && entries[0].units == std::vector<int>{0, 1} &&
                      entries[1].weight == 0.5 && entries[1].exponent == 0.5 &&
                      entries[1].default_weight == 1.0,
              "two instances, the same raw costs over the two lines, each with "
              "its own knobs");
    }
    {
        PackagingSchedule s = repeatSchedule();
        check(levelsAre(
                      levelsWith(
                              copyOf("squaredMakespanCost").offset("squaredMakespanCost", 22500.0),
                              s),
                      0, 0.0, -100000.0),
              "threshold offset 22500: 122500 - 22500 on line 0");
        check(levelsAre(levelsWith(copyOf("squaredMakespanCost")
                                           .offset("squaredMakespanCost", 22500.0)
                                           .clip("squaredMakespanCost", false),
                                   s),
                        0, 0.0, -77500.0),
              "literal offset 22500: the empty line is rewarded, the pool is not");
        check(levelsAre(
                      levelsWith(copyOf("squaredMakespanCost").offset("squaredMakespanCost", -1.0),
                                 s),
                      0, 0.0, -122501.0),
              "threshold offset -1 adds to the non-zero line only");
        check(levelsAre(levelsWith(copyOf("maxEndTimeCost")
                                           .soft("maxEndTimeCost")
                                           .weight("maxEndTimeCost", 3.0)
                                           .offset("maxEndTimeCost", 0.5)
                                           .clip("maxEndTimeCost", false),
                                   s),
                        0, 0.0, 3.0),
              "max end literal offset 0.5 at weight 3 on soft: 2 lines x (-1.5) "
              "-> +3 soft, not the pool");
        check(levelsAre(levelsWith(copyOf("afterIdealEndTimeCost")
                                           .offset("afterIdealEndTimeCost", 40.0)
                                           .clip("afterIdealEndTimeCost", false),
                                   s),
                        0, -20.0, 0.0),
              "after-ideal literal offset 40: (100 - 40) + (0 - 40) medium");
        check(levelsAre(levelsWith(copyOf("unassignedJobsCost")
                                           .offset("unassignedJobsCost", 20.0)
                                           .exponent("unassignedJobsCost", 2.0),
                                   s),
                        0, -900.0, 0.0),
              "unassigned threshold offset 20, exponent 2 on the total: (50 - 20)^2");
        check(levelsAre(levelsWith(copyOf("operatorCleaningConflictCost")
                                           .soft("operatorCleaningConflictCost")
                                           .offset("operatorCleaningConflictCost", 5.0)
                                           .clip("operatorCleaningConflictCost", false),
                                   s),
                        0, 0.0, 5.0),
              "cleaning-conflict literal offset 5 on the single total, on soft: +5 soft");
    }
    {
        // On hard the literal formula with an offset is refused at reset, for either sign and any
        // setter order: +0.5 would reward both lines, -0.5 would charge lines that end in time.
        auto resetRefusal = [](ConstraintAssembly assembly) {
            PackagingSchedule s = repeatSchedule();
            try {
                levelsWith(std::move(assembly), s);
            } catch (const std::logic_error& error) {
                return std::string(error.what());
            }
            return std::string();
        };
        auto refusal = [](const std::string& name) {
            return "Constraint '" + name +
                   "' cannot use clip=false with a non-zero offset on a level that counts "
                   "toward the hard score (hard 0 must mean no violation)";
        };
        check(resetRefusal(copyOf("maxEndTimeCost")
                                   .offset("maxEndTimeCost", 0.5)
                                   .clip("maxEndTimeCost", false)) == refusal("maxEndTimeCost") &&
                      resetRefusal(copyOf("maxEndTimeCost")
                                           .clip("maxEndTimeCost", false)
                                           .offset("maxEndTimeCost", -0.5)) ==
                              refusal("maxEndTimeCost"),
              "max end literal offset +-0.5 on hard: refused at reset");
        check(resetRefusal(copyOf("operatorCleaningConflictCost")
                                   .offset("operatorCleaningConflictCost", 5.0)
                                   .clip("operatorCleaningConflictCost", false)) ==
                      refusal("operatorCleaningConflictCost"),
              "cleaning-conflict literal offset on its default hard level: refused at reset");
        check(resetRefusal(copyOf("squaredMakespanCost")
                                   .offset("squaredMakespanCost", 22500.0)
                                   .clip("squaredMakespanCost", false)
                                   .hard("squaredMakespanCost")) ==
                              refusal("squaredMakespanCost") &&
                      resetRefusal(copyOf("afterIdealEndTimeCost")
                                           .hard("afterIdealEndTimeCost")
                                           .offset("afterIdealEndTimeCost", 40.0)
                                           .clip("afterIdealEndTimeCost", false)) ==
                              refusal("afterIdealEndTimeCost"),
              "a soft / medium literal pick moved to hard (before or after): refused at reset");
        check(resetRefusal(copyOf("maxEndTimeCost").offset("maxEndTimeCost", 0.5)).empty() &&
                      resetRefusal(copyOf("maxEndTimeCost").clip("maxEndTimeCost", false))
                              .empty() &&
                      resetRefusal(copyOf("afterIdealEndTimeCost")
                                           .offset("afterIdealEndTimeCost", 40.0)
                                           .clip("afterIdealEndTimeCost", false))
                              .empty(),
              "allowed: a hard threshold offset, hard clip=false with offset 0, and the "
              "literal formula on the into_soft medium");
    }
    {
        // Random walk: incremental == a fresh calculator of the same assembly.
        PackagingSchedule s = generateDemoData(/*lines*/ 4, /*jobs*/ 24);
        ScoreCalculator::prepare(s);
        DecomposedCalculator calculator;
        repeatedAssembly().into(calculator);
        optimaru::Editor<PackagingSchedule> editor(s, calculator);
        using Descriptor = optimaru::SolutionTraits<PackagingSchedule>;
        const int list_count = Descriptor::list_count(s);
        const int element_count = Descriptor::element_count(s);
        std::vector<int> list_of(element_count, -1);
        for (int l = 0; l < list_count; ++l) {
            for (int p = 0; p < Descriptor::list_size(s, l); ++p)
                list_of[Descriptor::element_at(s, l, p)] = l;
        }
        auto indexWithin = [&](int list, int element) {
            for (int p = 0; p < Descriptor::list_size(s, list); ++p) {
                if (Descriptor::element_at(s, list, p) == element) return p;
            }
            return -1;
        };
        std::mt19937_64 rng(321);
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        int mismatches = 0;
        int mediumSteps = 0;
        double drift = 0.0;
        const int steps = 1500;
        for (int step = 0; step < steps && element_count > 0; ++step) {
            const int element = static_cast<int>(rng() % element_count);
            if (unit(rng) < 0.8) {
                const int from = list_of[element];
                if (from >= 0) editor.remove(from, indexWithin(from, element));
                const int to = static_cast<int>(rng() % list_count);
                const int position = static_cast<int>(
                        rng() % static_cast<unsigned>(Descriptor::list_size(s, to) + 1));
                editor.insert(to, position, element);
                list_of[element] = to;
            } else {
                const int list = static_cast<int>(rng() % list_count);
                const int size = Descriptor::list_size(s, list);
                if (size < 2) continue;
                int first = static_cast<int>(rng() % size);
                int last = static_cast<int>(rng() % size);
                if (first > last) std::swap(first, last);
                editor.reverse(list, first, last);
            }
            const optimaru::Score incremental = editor.score();
            PackagingSchedule shadow = s;
            DecomposedCalculator fresh;
            repeatedAssembly().into(fresh);
            fresh.rebuild(shadow);
            const optimaru::Score full = fresh.score();
            if (fresh.level_scores().medium != 0.0) ++mediumSteps;
            drift = std::max(drift, std::fabs(full.soft - incremental.soft));
            if (!optimaru::scores_agree(incremental, full)) ++mismatches;
        }
        std::printf("    largest soft drift %.3g\n", drift);
        check(mismatches == 0, std::to_string(steps) +
                                       " random list moves with repeated, shifted components: "
                                       "incremental == fresh");
        check(mediumSteps > 0, "the walk visits medium states");
    }
    {
        PackagingSchedule s = generateDemoData(/*lines*/ 3, /*jobs*/ 12);
        Solver::Config config;
        config.time_limit = std::chrono::seconds(2);
        config.step_limit = 5000;
        config.seed = 5;
        config.score_checks = optimaru::ScoreChecks::Full;
        config.ruin_recreate_unimproved_step_trigger = 200;
        config.ruin_recreate_polish_steps = 100;
        DecomposedCalculator calculator;
        repeatedAssembly().into(calculator);
        bool corrupted = false;
        try {
            Solver solver(config);
            solver.solve(s, calculator);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        check(!corrupted, "FULL_ASSERT solve with repeated, shifted components");
        DecomposedCalculator fresh;
        repeatedAssembly().into(fresh);
        check(!corrupted && sameScore(s.score, scoreWith(fresh, s)),
              "the reported score == a fresh recompute of the same assembly");
    }
    std::printf("\n");
}

}  // namespace

int main() {
    verifyAssemblyParity();
    verifyConstraintTotals();
    verifyOverrides();
    verifyFullAssertSolve();
    verifyRawCostsByHand();
    verifyCatalog();
    verifyMediumLevel();
    verifyMediumIncremental();
    verifyPluginCallbackLevels();
    verifyRepeatsAndOffsets();

    if (failures == 0) {
        std::printf("All food-packaging plugin checks PASSED.\n");
        return 0;
    }
    std::printf("%d food-packaging plugin check(s) FAILED.\n", failures);
    return 1;
}
