// Tests of the constraint components and the assembly (pjs/constraints.hpp).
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

#include "pjs/constraints.hpp"
#include "pjs/model/domain.hpp"
#include "pjs/score/calculation/score_calculator.hpp"
#include "pjs/solver.hpp"
#include "pjs_fixtures.hpp"
#include "pjs_reference.hpp"
#include "optimaru/solution/editor.hpp"

using namespace pjs;
using namespace pjs_test;

namespace {

using optimaru::testing::throwsInvalid;

Score scoreWith(DecomposedCalculator& calculator, ProjectJobSchedule& s) {
    ScoreCalculator::prepare(s);  // idempotent; the components require it
    calculator.rebuild(s);
    return fromEngineScore(calculator.score());
}

// The defaults, one that is off by default at weight 1 so that a wrong cost shows.
void assemble(DecomposedCalculator& calculator) {
    ConstraintAssembly assembly = defaultConstraints();
    for (const auto& row : defaultConstraints().info())
        if (!row.default_enabled) assembly.weight(row.name, 1.0);
    assembly.into(calculator);
}

std::vector<std::vector<double>> unitCosts(const DecomposedCalculator& calculator) {
    std::vector<std::vector<double>> costs;
    for (const auto& entry : calculator.constraint_costs()) costs.push_back(entry.unit_costs);
    return costs;
}

// The default assembly == the independent scorer, on random plans with some left unassigned.
void verifyAssemblyParity() {
    std::printf("== Default assembly == the reference ==\n");
    ProjectJobSchedule s = buildRandomInstance(/*projects*/ 2,
                                               /*standardPerProject*/ 6,
                                               /*seed*/ 7,
                                               /*delayRangeSize*/ 12);
    ScoreCalculator::prepare(s);

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);

    std::mt19937_64 rng(99);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    int mismatches = 0;
    const int rounds = 300;
    for (int round = 0; round < rounds; ++round) {
        for (int a = 0; a < s.allocationCount(); ++a) {
            if (s.jobTypeOf(a) != JobType::STANDARD) continue;  // sources/sinks stay preassigned
            s.allocations[a].modeDelay =
                    unit(rng) < 0.10 ? -1 : static_cast<int>(rng() % s.value_count());
        }
        const Score plugin = scoreWith(calculator, s);
        const Score expected = reference::score(s);
        if (!(plugin == expected)) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @round %d: plugin=%s expected=%s\n", round,
                            plugin.str().c_str(), expected.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(rounds) + " random assignments score identically");
    std::printf("\n");
}

// A random walk of changes, swaps and unassignments through the Editor: the score and every raw
// cost equal those of an assembly built from nothing.
void verifyIncremental() {
    std::printf("== (a) Incremental == full recompute ==\n");
    ProjectJobSchedule s = buildRandomInstance(/*projects*/ 2,
                                               /*standardPerProject*/ 6,
                                               /*seed*/ 7,
                                               /*delayRangeSize*/ 40);
    ScoreCalculator::prepare(s);

    DecomposedCalculator calculator;
    assemble(calculator);
    optimaru::Editor<ProjectJobSchedule> editor(s, calculator);
    ProjectJobSchedule shadow = s;

    std::mt19937_64 rng(123);
    const int allocationCount = s.allocationCount();
    const int value_count = s.value_count();
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    int mismatches = 0;
    int costMismatches = 0;
    int referenceMismatches = 0;
    const int steps = 3000;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
            // A change; one in ten unassigns, like a ruin.
            const int allocation = static_cast<int>(rng() % allocationCount);
            const int value = (unit(rng) < 0.10) ? -1 : static_cast<int>(rng() % value_count);
            editor.assign(allocation, value);
        } else {
            // A swap, also between jobs with different mode counts.
            const int a = static_cast<int>(rng() % allocationCount);
            const int b = static_cast<int>(rng() % allocationCount);
            const int va = s.allocations[a].modeDelay;
            const int vb = s.allocations[b].modeDelay;
            editor.assign(a, vb);
            editor.assign(b, va);
        }
        for (int i = 0; i < allocationCount; ++i)
            shadow.allocations[i].modeDelay = s.allocations[i].modeDelay;
        DecomposedCalculator fresh;
        assemble(fresh);
        fresh.rebuild(shadow);
        const optimaru::Score full = fresh.score();
        const optimaru::Score incremental = editor.score();
        if (!(full == incremental) && ++mismatches <= 3) {
            std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                        incremental.str().c_str(), full.str().c_str());
        }
        ProjectJobSchedule copy = shadow;
        if (!(ScoreCalculator::score(copy) == reference::score(copy))) ++referenceMismatches;
        if (unitCosts(calculator) != unitCosts(fresh)) ++costMismatches;
    }
    check(mismatches == 0, std::to_string(steps) + " random moves, incremental == full recompute");
    check(costMismatches == 0, "and so is every raw cost");
    check(referenceMismatches == 0, "the default score == the reference after each move");
    std::printf("\n");
}

// The constraints share one ScheduleDates, which looks only at the allocations a change can move,
// once per score. Undoing a change and making the next one is one look.
void verifySharedDates() {
    std::printf("== Shared dates (ScheduleDates) ==\n");
    // source -> a -> b -> sink, and a second project beside it.
    ProjectJobSchedule s = makeBase(10, /*renewable*/ true, 0);
    const int source = addJob(s, JobType::SOURCE, 0, 0, {}, 0);
    const int a = addJob(s, JobType::STANDARD, 2, 1, {source}, 0);
    const int b = addJob(s, JobType::STANDARD, 2, 1, {a}, 0);
    addJob(s, JobType::SINK, 0, 0, {b}, 0);
    for (int i = 0; i < 6; ++i) addJob(s, JobType::STANDARD, 1, 1, {}, 0);
    ScoreCalculator::prepare(s);

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    optimaru::Editor<ProjectJobSchedule> editor(s, calculator);
    static_cast<void>(editor.score());
    ScheduleDates* dates = calculator.shared_context<ScheduleDates>();
    check(dates != nullptr, "the assembly holds one ScheduleDates");
    if (dates == nullptr) return;
    const auto looksOf = [&](const auto& change) {
        const std::uint64_t before = dates->recomputed();
        change();
        static_cast<void>(editor.score());
        static_cast<void>(editor.score());
        return static_cast<int>(dates->recomputed() - before);
    };
    check(looksOf([&] { editor.assign(a, s.valueOf(3, 0)); }) == 3,
          "a delay of the first job looks at it, the next job and the sink");
    check(looksOf([&] {
              editor.assign(a, s.valueOf(0, 0));
              editor.assign(b, s.valueOf(4, 0));
          }) == 3,
          "two changes before a score are one look");
    check(looksOf([&] {
              editor.assign(a, s.valueOf(1, 0));
              editor.assign(a, s.valueOf(0, 0));
          }) == 1,
          "a change that is undone moves nothing downstream");
    std::printf("\n");
}

// Single-component assemblies.
void verifyPartialAssemblies() {
    std::printf("== (b) Single-component assemblies ==\n");

    {  // nonRenewableResourceCapacityCost alone: 7 + 6 against a capacity of
       // 10.
        ProjectJobSchedule s = makeBase(10, /*renewable*/ false, 0);
        addJob(s, JobType::SOURCE, 0, 0, {}, 0);
        addJob(s, JobType::STANDARD, 1, 7, {0}, 0);
        addJob(s, JobType::STANDARD, 1, 6, {0}, 0);
        DecomposedCalculator calculator;
        calculator.emplace<NonRenewableResourceCapacityCost>();
        checkScore("nonRenewableResourceCapacityCost alone", scoreWith(calculator, s), -3, 0, 0);
    }
    {  // Within capacity: silent.
        ProjectJobSchedule s = makeBase(13, /*renewable*/ false, 0);
        addJob(s, JobType::SOURCE, 0, 0, {}, 0);
        addJob(s, JobType::STANDARD, 1, 7, {0}, 0);
        addJob(s, JobType::STANDARD, 1, 6, {0}, 0);
        DecomposedCalculator calculator;
        calculator.emplace<NonRenewableResourceCapacityCost>();
        checkScore("nonRenewableResourceCapacityCost within capacity", scoreWith(calculator, s), 0,
                   0, 0);
    }
    {  // renewableResourceCapacityCost alone: two overlapping jobs needing
        // 7 + 6 on one day against a capacity of 10.
        ProjectJobSchedule s = makeBase(10, /*renewable*/ true, 0);
        addJob(s, JobType::SOURCE, 0, 0, {}, 0);
        addJob(s, JobType::STANDARD, 1, 7, {0}, 0);
        addJob(s, JobType::STANDARD, 1, 6, {0}, 0);
        DecomposedCalculator calculator;
        calculator.emplace<RenewableResourceCapacityCost>();
        checkScore("renewableResourceCapacityCost alone", scoreWith(calculator, s), -3, 0, 0);
    }
    {  // The same two jobs on different days: nothing is over capacity.
        ProjectJobSchedule s = makeBase(10, /*renewable*/ true, 0);
        addJob(s, JobType::SOURCE, 0, 0, {}, 0);
        addJob(s, JobType::STANDARD, 1, 7, {0}, /*delay*/ 0);
        addJob(s, JobType::STANDARD, 1, 6, {0}, /*delay*/ 1);
        DecomposedCalculator calculator;
        calculator.emplace<RenewableResourceCapacityCost>();
        checkScore("renewableResourceCapacityCost on separate days", scoreWith(calculator, s), 0, 0,
                   0);
    }
    {  // projectDelayCost alone: a sink ending on day 3 against a critical
        // path end date of 1.
        ProjectJobSchedule s = makeBase(100, true, /*criticalPathDuration*/ 1);
        addJob(s, JobType::SOURCE, 0, 0, {}, 0);
        addJob(s, JobType::STANDARD, 3, 0, {0}, 0);
        addJob(s, JobType::SINK, 0, 0, {1}, 0);
        DecomposedCalculator calculator;
        calculator.emplace<ProjectDelayCost>();
        checkScore("projectDelayCost alone", scoreWith(calculator, s), 0, -2, 0);
    }
    {  // makespanCost alone: the same schedule's last sink end date.
        ProjectJobSchedule s = makeBase(100, true, /*criticalPathDuration*/ 1);
        addJob(s, JobType::SOURCE, 0, 0, {}, 0);
        addJob(s, JobType::STANDARD, 3, 0, {0}, 0);
        addJob(s, JobType::SINK, 0, 0, {1}, 0);
        DecomposedCalculator calculator;
        calculator.emplace<MakespanCost>();
        checkScore("makespanCost alone", scoreWith(calculator, s), 0, 0, -3);
    }
    std::printf("\n");
}

void verifyOverrides() {
    std::printf("== (c) Weight / level overrides ==\n");
    ProjectJobSchedule s = makeBase(10, /*renewable*/ false, 0);
    addJob(s, JobType::SOURCE, 0, 0, {}, 0);
    addJob(s, JobType::STANDARD, 1, 7, {0}, 0);
    addJob(s, JobType::STANDARD, 1, 6, {0}, 0);

    {
        DecomposedCalculator calculator;
        calculator.emplace<NonRenewableResourceCapacityCost>(10.0);
        checkScore("nonRenewableResourceCapacityCost re-weighted to 10", scoreWith(calculator, s),
                   -30, 0, 0);
    }
    {
        DecomposedCalculator calculator;
        auto component = std::make_unique<NonRenewableResourceCapacityCost>();
        component->level = optimaru::Level::Soft;
        calculator.add(std::move(component));
        checkScore("nonRenewableResourceCapacityCost demoted to soft", scoreWith(calculator, s), 0,
                   0, -3);
    }
    {
        // The exponent shapes the raw excess of 3.
        DecomposedCalculator calculator;
        auto component = std::make_unique<NonRenewableResourceCapacityCost>();
        component->exponent = 2.0;
        calculator.add(std::move(component));
        checkScore("nonRenewableResourceCapacityCost with exponent 2", scoreWith(calculator, s), -9,
                   0, 0);
    }
    std::printf("\n");
}

void verifyConstraintTotals() {
    std::printf("== (d) constraintTotals() explains the score ==\n");
    ProjectJobSchedule s = buildRandomInstance(/*projects*/ 2,
                                               /*standardPerProject*/ 5,
                                               /*seed*/ 13,
                                               /*delayRangeSize*/ 10);
    ScoreCalculator::prepare(s);
    std::mt19937_64 rng(5);
    for (int a = 0; a < s.allocationCount(); ++a) {
        if (s.jobTypeOf(a) == JobType::STANDARD)
            s.allocations[a].modeDelay = static_cast<int>(rng() % s.value_count());
    }

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(s);
    const optimaru::Score score = calculator.score();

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
    check(std::fabs(-hard - static_cast<double>(score.hard)) < 1e-9 &&
                  std::fabs(-soft - score.soft) < 1e-3,
          "per-constraint totals sum to the reported score");
    check(calculator.constraint_totals().size() == defaultConstraints().names().size(),
          "one total per assembled component");
    std::printf("\n");
}

// Every constraint and every move of the use case. pjs_test does the same at the defaults.
void verifyFullAssertSolve() {
    std::printf("== (e) FULL_ASSERT plugin solve ==\n");
    ProjectJobSchedule s = buildRandomInstance(/*projects*/ 2,
                                               /*standardPerProject*/ 4,
                                               /*seed*/ 11,
                                               /*delayRangeSize*/ 8);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.step_limit = 5000;
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    config.ruin_recreate_unimproved_step_trigger = 200;
    config.ruin_recreate_polish_steps = 100;
    CatalogMoves::for_each(
            [&](auto tag) { config.own_moves.on<typename decltype(tag)::type>() = true; });

    DecomposedCalculator calculator;
    assemble(calculator);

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
        assemble(fresh);
        check(s.score == scoreWith(fresh, s), "plugin-reported score == full recompute");
    }
    std::printf("\n");
}

// One project (release 0), a renewable resource "ren" and a non-renewable one "non": SOURCE -> {A,
// B} -> SINK, all at delay 0.
//   A: 2 days, needs ren 7 and non 8;  B: 1 day, needs ren 6 and non 6.
// A runs on days [0, 2), B on [0, 1), the SINK ends on day 2.
ProjectJobSchedule handSchedule(int renewableCapacity, int nonRenewableCapacity,
                                int criticalPathDuration) {
    ProjectJobSchedule schedule;
    schedule.projects.push_back({"P", 0, criticalPathDuration});
    schedule.resources.push_back({"ren", renewableCapacity, true, 0});
    schedule.resources.push_back({"non", nonRenewableCapacity, false, 0});
    const auto job = [&schedule](JobType type, int duration, std::vector<ResourceRequirement> needs,
                                 std::vector<int> predecessors) {
        Job j;
        j.id = std::to_string(schedule.jobs.size());
        j.project = 0;
        j.jobType = type;
        j.executionModes.push_back({"m" + j.id, duration, std::move(needs)});
        schedule.jobs.push_back(j);
        Allocation allocation;
        allocation.id = j.id;
        allocation.job = static_cast<int>(schedule.jobs.size()) - 1;
        allocation.predecessorAllocations = std::move(predecessors);
        allocation.modeDelay = 0;
        schedule.allocations.push_back(allocation);
        return schedule.allocationCount() - 1;
    };
    const int source = job(JobType::SOURCE, 0, {}, {});
    const int a = job(JobType::STANDARD, 2, {{0, 7}, {1, 8}}, {source});
    const int b = job(JobType::STANDARD, 1, {{0, 6}, {1, 6}}, {source});
    job(JobType::SINK, 0, {}, {a, b});
    return schedule;
}

std::vector<double> rawCosts(ProjectJobSchedule& schedule, const std::string& name) {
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
    std::printf("== (f) Raw costs by hand (constraintCosts) ==\n");
    using V = std::vector<double>;
    {
        // ren (10 per day): day 0 has 7 + 6 = 13, 3 over. non (10 in all): 8 + 6 = 14, 4 over. The
        // critical path ends on day 1, the SINK on day 2: 1 late, makespan 2.
        ProjectJobSchedule s = handSchedule(10, 10, 1);
        check(rawCosts(s, "nonRenewableResourceCapacityCost") == V{4.0},
              "nonRenewableResourceCapacityCost positive: 8 + 6 - 10 = 4");
        check(rawCosts(s, "renewableResourceCapacityCost") == V{3.0},
              "renewableResourceCapacityCost positive: day 0, 13 - 10 = 3");
        check(rawCosts(s, "projectDelayCost") == V{1.0},
              "projectDelayCost positive: SINK end 2 - critical path end 1");
        check(rawCosts(s, "makespanCost") == V{2.0},
              "makespanCost positive: the SINK ends on day 2");
        checkScore("the hand schedule at the default weights", ScoreCalculator::score(s), -7, -1,
                   -2);
    }
    {
        // Capacities 13 / 14 hold exactly, and the critical path ends with the SINK.
        ProjectJobSchedule s = handSchedule(13, 14, 2);
        check(rawCosts(s, "nonRenewableResourceCapacityCost") == V{0.0},
              "nonRenewableResourceCapacityCost zero: 14 within 14");
        check(rawCosts(s, "renewableResourceCapacityCost") == V{0.0},
              "renewableResourceCapacityCost zero: 13 within 13 on day 0");
        check(rawCosts(s, "projectDelayCost") == V{0.0},
              "projectDelayCost zero: the SINK ends on its critical path end");
    }
    {
        // Only milestones of duration 0: the project ends on day 0.
        ProjectJobSchedule s = makeBase(10, true, 0);
        addJob(s, JobType::SOURCE, 0, 0, {}, 0);
        addJob(s, JobType::SINK, 0, 0, {0}, 0);
        check(rawCosts(s, "makespanCost") == V{0.0}, "makespanCost zero: every SINK ends on day 0");
    }
    std::printf("\n");
}

// The level and weight of every component, and the guards on both.
void verifyCatalog() {
    std::printf("== (g) Catalog and guards ==\n");
    using optimaru::Level;
    struct Row {
        const char* name;
        Level level;
        double weight;
    };
    const Row expected[] = {{"nonRenewableResourceCapacityCost", Level::Hard, 1.0},
                            {"renewableResourceCapacityCost", Level::Hard, 1.0},
                            {"projectDelayCost", Level::Medium, 1.0},
                            {"makespanCost", Level::Soft, 1.0}};
    const auto rows = defaultConstraints().info();
    for (const Row& row : expected) {
        const auto found = std::find_if(rows.begin(), rows.end(),
                                        [&](const auto& info) { return info.name == row.name; });
        check(found != rows.end() && found->default_level == row.level &&
                      found->default_weight == row.weight && found->level_flippable &&
                      !found->reward && found->is_global && found->default_enabled,
              std::string("info(): ") + row.name + " has its level and weight");
    }
    check(!throwsInvalid([] { defaultConstraints().soft("nonRenewableResourceCapacityCost"); }) &&
                  !throwsInvalid([] { defaultConstraints().hard("makespanCost"); }) &&
                  !throwsInvalid([] { defaultConstraints().hard("projectDelayCost"); }) &&
                  !throwsInvalid([] { defaultConstraints().soft("projectDelayCost"); }),
          "every level flips (medium to hard or soft too)");
    check(throwsInvalid([] { defaultConstraints().weight("makespanCost", -2.0); }),
          "a negative weight is refused");
    check(throwsInvalid(
                  [] { defaultConstraints().exponent("renewableResourceCapacityCost", 0.0); }),
          "a non-positive exponent is refused");
    check(throwsInvalid([] { defaultConstraints().weight("noSuchConstraint", 2.0); }) &&
                  throwsInvalid([] { defaultConstraints().hard("noSuchCost"); }),
          "an unknown registry name is refused");
    std::printf("\n");
}

using LevelScores = DecomposedCalculator::LevelScores;

LevelScores levelsWith(ConstraintAssembly assembly, ProjectJobSchedule& schedule) {
    ScoreCalculator::prepare(schedule);
    DecomposedCalculator calculator;
    std::move(assembly).into(calculator);
    calculator.rebuild(schedule);
    calculator.score();
    return calculator.level_scores();
}

bool levelsAre(const LevelScores& levels, std::int64_t hard, double medium, double soft) {
    return levels.hard == hard && levels.medium == medium && levels.soft == soft;
}

void verifyMediumLevel() {
    std::printf("== (h) Medium level ==\n");
    // The hand schedule: 4 + 3 hard, 1 day of project delay, makespan 2.
    ProjectJobSchedule s = handSchedule(10, 10, 1);
    const Score recomputed = ScoreCalculator::score(s);
    {
        ScoreCalculator::prepare(s);
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        calculator.rebuild(s);
        const optimaru::Score engine = calculator.score();
        check(engine.hard == -7 && engine.soft == -2.0 - 1.0 * static_cast<double>(kMediumUnit),
              "default: medium folded into soft x 10^9");
        const optimaru::Score adapter = toEngineScore(recomputed);
        check(engine.hard == adapter.hard && engine.soft == adapter.soft,
              "default: the fold equals the domain's Score adapter");
        check(levelsAre(calculator.level_scores(), -7, -1.0, -2.0),
              "levelScores() reports the unfolded levels");
    }
    check(levelsAre(levelsWith(defaultConstraints().hard("projectDelayCost"), s), -8, 0.0, -2.0),
          "projectDelayCost hard(): one hard unit per raw day");
    check(levelsAre(levelsWith(defaultConstraints().soft("projectDelayCost"), s), -7, 0.0, -3.0),
          "projectDelayCost soft(): one soft unit per raw day, outside the "
          "fold");
    check(levelsAre(levelsWith(defaultConstraints().weight("projectDelayCost", 3), s), -7, -3.0,
                    -2.0),
          "projectDelayCost weight 3 stays in medium units");
    check(levelsAre(levelsWith(defaultConstraints().level("makespanCost", optimaru::Level::Medium),
                               s),
                    -7, -3.0, 0.0),
          "level(Medium): makespanCost moves onto medium");
    check(levelsAre(levelsWith(defaultConstraints()
                                       .level("makespanCost", optimaru::Level::Medium)
                                       .weight("makespanCost", 2),
                               s),
                    -7, -5.0, 0.0),
          "a weight on a moved constraint is in medium units");
    check(levelsAre(levelsWith(defaultConstraints().level("renewableResourceCapacityCost",
                                                          optimaru::Level::Medium),
                               s),
                    -4, -4.0, -2.0),
          "level(Medium): a hard constraint moves onto medium too");
    {
        // solve(schedule, calculator) reports the assembly's levels. One 3-day job, critical path 1
        // day: at best the SINK ends on day 3, 2 late. With projectDelayCost on soft those 2 days
        // are soft, next to the makespan of 3.
        ProjectJobSchedule one = makeBase(10, true, /*criticalPathDuration*/ 1);
        one.delayRangeSize = 5;
        addJob(one, JobType::SOURCE, 0, 0, {}, 0);
        addJob(one, JobType::STANDARD, 3, 0, {0});
        addJob(one, JobType::SINK, 0, 0, {1}, 0);
        Solver::Config config;
        config.time_limit = std::chrono::milliseconds(300);
        config.step_limit = 20000;
        config.seed = 1;
        DecomposedCalculator calculator;
        defaultConstraints().soft("projectDelayCost").into(calculator);
        Solver(config).solve(one, calculator);
        checkScore("solve() with projectDelayCost demoted", one.score, 0, 0, -5);
    }
    {
        // on_new_best reports the calculator's levels: with the delay on soft at weight 10^9 the
        // soft total is 2 * 10^9 + 3, which a decoded fold would split into 2 medium and 3 soft.
        ProjectJobSchedule one = makeBase(10, true, /*criticalPathDuration*/ 1);
        one.delayRangeSize = 5;
        addJob(one, JobType::SOURCE, 0, 0, {}, 0);
        addJob(one, JobType::STANDARD, 3, 0, {0});
        addJob(one, JobType::SINK, 0, 0, {1}, 0);
        std::vector<Score> reported;
        Solver::Config config;
        config.time_limit = std::chrono::milliseconds(300);
        config.step_limit = 20000;
        config.seed = 1;
        config.on_new_best = [&reported](std::int64_t, const Score& best) {
            reported.push_back(best);
        };
        DecomposedCalculator calculator;
        defaultConstraints()
                .soft("projectDelayCost")
                .weight("projectDelayCost", static_cast<double>(kMediumUnit))
                .into(calculator);
        Solver(config).solve(one, calculator);
        checkScore("solve() with projectDelayCost demoted at weight 10^9", one.score, 0, 0,
                   -(2 * kMediumUnit + 3));
        bool noMedium = !reported.empty();
        for (const Score& best : reported) noMedium = noMedium && best.medium == 0;
        check(noMedium, "onNewBest never files the soft total under medium");
        check(!reported.empty() && reported.back() == one.score,
              "the last onNewBest score equals the final schedule.score");
    }
    std::printf("\n");
}

// Incremental == full recompute with the medium term overridden, over changes, swaps and
// unassignments.
void verifyMediumIncremental() {
    std::printf("== (i) Medium overrides: incremental == full ==\n");
    const std::vector<std::pair<std::string, std::function<ConstraintAssembly()>>> variants{
            {"projectDelayCost hard", [] { return defaultConstraints().hard("projectDelayCost"); }},
            {"projectDelayCost soft", [] { return defaultConstraints().soft("projectDelayCost"); }},
            {"projectDelayCost weight 3",
             [] { return defaultConstraints().weight("projectDelayCost", 3); }},
            {"makespanCost on medium",
             [] { return defaultConstraints().level("makespanCost", optimaru::Level::Medium); }},
    };
    for (const auto& [label, assembly] : variants) {
        ProjectJobSchedule s = buildRandomInstance(/*projects*/ 2,
                                                   /*standardPerProject*/ 5,
                                                   /*seed*/ 17,
                                                   /*delayRangeSize*/ 10);
        ScoreCalculator::prepare(s);
        DecomposedCalculator calculator;
        assembly().into(calculator);
        optimaru::Editor<ProjectJobSchedule> editor(s, calculator);
        ProjectJobSchedule shadow = s;

        std::mt19937_64 rng(31);
        std::vector<int> movable;
        for (int a = 0; a < s.allocationCount(); ++a) {
            if (s.jobTypeOf(a) == JobType::STANDARD) movable.push_back(a);
        }
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        int mismatches = 0;
        bool sawMedium = false;
        const int steps = 400;
        for (int step = 0; step < steps; ++step) {
            const int a = movable[rng() % movable.size()];
            if (unit(rng) < 0.75) {
                editor.assign(a, unit(rng) < 0.10 ? -1 : static_cast<int>(rng() % s.value_count()));
            } else {
                const int b = movable[rng() % movable.size()];
                const int va = s.allocations[a].modeDelay;
                const int vb = s.allocations[b].modeDelay;
                editor.assign(a, vb);
                editor.assign(b, va);
            }
            for (int i = 0; i < s.allocationCount(); ++i)
                shadow.allocations[i].modeDelay = s.allocations[i].modeDelay;
            DecomposedCalculator fresh;
            assembly().into(fresh);
            fresh.rebuild(shadow);
            const optimaru::Score full = fresh.score();
            const optimaru::Score incremental = editor.score();
            const LevelScores levels = calculator.level_scores();
            const LevelScores fullLevels = fresh.level_scores();
            sawMedium = sawMedium || levels.medium != 0.0;
            if (!(full == incremental) || levels.hard != fullLevels.hard ||
                levels.medium != fullLevels.medium || levels.soft != fullLevels.soft) {
                ++mismatches;
            }
        }
        check(mismatches == 0, label + ": " + std::to_string(steps) +
                                       " random moves, incremental == full recompute");
        if (label == "projectDelayCost weight 3" || label == "makespanCost on medium")
            check(sawMedium, label + ": the walk scores a medium term");
    }
    std::printf("\n");
}

// A fresh copy of one default component, to append with add_instances(), as the Python bindings do
// for a pick list. All are globals: exponent, offset and clip shape each copy's one total.
ConstraintAssembly copyOf(const std::string& name) {
    ConstraintAssembly copy = defaultConstraints();
    copy.only({name});
    return copy;
}

ConstraintAssembly repeatedAssembly() {
    ConstraintAssembly assembly = defaultConstraints();
    assembly.offset("makespanCost", 3.0);
    assembly.add_instances(std::move(copyOf("makespanCost")
                                             .weight("makespanCost", 2.0)
                                             .offset("makespanCost", 10.0)
                                             .clip("makespanCost", false)));
    // On soft: hard refuses the literal formula with an offset.
    assembly.add_instances(std::move(copyOf("renewableResourceCapacityCost")
                                             .soft("renewableResourceCapacityCost")
                                             .weight("renewableResourceCapacityCost", 2.0)
                                             .offset("renewableResourceCapacityCost", 1.0)
                                             .clip("renewableResourceCapacityCost", false)));
    assembly.add_instances(std::move(copyOf("renewableResourceCapacityCost")
                                             .weight("renewableResourceCapacityCost", 2.0)
                                             .offset("renewableResourceCapacityCost", 1.0)));
    assembly.add_instances(std::move(copyOf("projectDelayCost")
                                             .exponent("projectDelayCost", 2.0)
                                             .offset("projectDelayCost", 1.0)));
    assembly.add_instances(std::move(copyOf("projectDelayCost")
                                             .soft("projectDelayCost")
                                             .weight("projectDelayCost", 3.0)
                                             .offset("projectDelayCost", -2.0)
                                             .clip("projectDelayCost", false)));
    assembly.add_instances(std::move(copyOf("nonRenewableResourceCapacityCost")
                                             .offset("nonRenewableResourceCapacityCost", -1.0)));
    return assembly;
}

void verifyRepeatsAndOffsets() {
    std::printf("== (j) Repeated components, offset / clip ==\n");
    // The hand schedule: non-renewable 4, renewable 3 (hard), project delay 1 (medium), makespan 2
    // (soft).
    {
        ProjectJobSchedule s = handSchedule(10, 10, 1);
        ScoreCalculator::prepare(s);
        ConstraintAssembly twice = copyOf("makespanCost");
        twice.add_instances(std::move(
                copyOf("makespanCost").weight("makespanCost", 2.0).exponent("makespanCost", 2.0)));
        DecomposedCalculator calculator;
        std::move(twice).into(calculator);
        calculator.rebuild(s);
        calculator.score();
        check(levelsAre(calculator.level_scores(), 0, 0.0, -(2.0 + 2.0 * 4)),
              "makespan + 2 x makespan^2: -10 soft");
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 2 && entries[0].unit_costs == entries[1].unit_costs &&
                      entries[0].unit_costs == std::vector<double>{2.0} && entries[0].is_global &&
                      entries[1].is_global && entries[1].weight == 2.0 &&
                      entries[1].exponent == 2.0 && entries[1].default_weight == 1.0,
              "two global instances, the same total, each with its own knobs");
    }
    {
        ProjectJobSchedule s = handSchedule(10, 10, 1);
        check(levelsAre(levelsWith(copyOf("renewableResourceCapacityCost")
                                           .offset("renewableResourceCapacityCost", 1.0),
                                   s),
                        -2, 0.0, 0.0),
              "renewable threshold offset 1: (3 - 1) once");
        check(levelsAre(levelsWith(copyOf("renewableResourceCapacityCost")
                                           .soft("renewableResourceCapacityCost")
                                           .offset("renewableResourceCapacityCost", 5.0)
                                           .clip("renewableResourceCapacityCost", false),
                                   s),
                        0, 0.0, 2.0),
              "renewable literal offset 5 on soft: (3 - 5) once, +2 soft");
        check(levelsAre(levelsWith(copyOf("nonRenewableResourceCapacityCost")
                                           .offset("nonRenewableResourceCapacityCost", -1.0),
                                   s),
                        -5, 0.0, 0.0),
              "non-renewable threshold offset -1: 4 + 1");
        check(levelsAre(levelsWith(copyOf("nonRenewableResourceCapacityCost")
                                           .weight("nonRenewableResourceCapacityCost", 3.0)
                                           .offset("nonRenewableResourceCapacityCost", 3.5),
                                   s),
                        -2, 0.0, 0.0),
              "non-renewable threshold offset 3.5 at weight 3: 1.5 -> 2 hard");
        check(levelsAre(levelsWith(copyOf("nonRenewableResourceCapacityCost")
                                           .soft("nonRenewableResourceCapacityCost")
                                           .weight("nonRenewableResourceCapacityCost", 3.0)
                                           .offset("nonRenewableResourceCapacityCost", 3.5)
                                           .clip("nonRenewableResourceCapacityCost", false),
                                   s),
                        0, 0.0, -1.5),
              "non-renewable literal offset 3.5 at weight 3 on soft: -1.5 soft (not rounded)");
        check(levelsAre(levelsWith(copyOf("projectDelayCost")
                                           .offset("projectDelayCost", 3.0)
                                           .clip("projectDelayCost", false),
                                   s),
                        0, 2.0, 0.0),
              "project delay literal offset 3: (1 - 3), +2 medium");
        check(levelsAre(levelsWith(copyOf("makespanCost")
                                           .offset("makespanCost", 1.0)
                                           .exponent("makespanCost", 3.0),
                                   s),
                        0, 0.0, -1.0),
              "makespan threshold offset 1, exponent 3: (2 - 1)^3");
    }
    {
        // On hard the literal formula with an offset is refused at reset, for either sign and any
        // setter order: +5 would turn an overload of 3 into a reward of 2, -1 would charge a
        // schedule without one.
        auto resetRefusal = [](ConstraintAssembly assembly) {
            ProjectJobSchedule s = handSchedule(10, 10, 1);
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
        check(resetRefusal(copyOf("renewableResourceCapacityCost")
                                   .offset("renewableResourceCapacityCost", 5.0)
                                   .clip("renewableResourceCapacityCost", false)) ==
                              refusal("renewableResourceCapacityCost") &&
                      resetRefusal(copyOf("renewableResourceCapacityCost")
                                           .clip("renewableResourceCapacityCost", false)
                                           .offset("renewableResourceCapacityCost", -1.0)) ==
                              refusal("renewableResourceCapacityCost"),
              "renewable literal offset +5 / -1 on hard: refused at reset");
        check(resetRefusal(copyOf("nonRenewableResourceCapacityCost")
                                   .offset("nonRenewableResourceCapacityCost", 3.5)
                                   .clip("nonRenewableResourceCapacityCost", false)) ==
                      refusal("nonRenewableResourceCapacityCost"),
              "non-renewable literal offset on its default hard level: refused at reset");
        check(resetRefusal(copyOf("makespanCost")
                                   .offset("makespanCost", 5.0)
                                   .clip("makespanCost", false)
                                   .hard("makespanCost")) == refusal("makespanCost") &&
                      resetRefusal(copyOf("projectDelayCost")
                                           .hard("projectDelayCost")
                                           .offset("projectDelayCost", 3.0)
                                           .clip("projectDelayCost", false)) ==
                              refusal("projectDelayCost"),
              "a soft / medium literal pick moved to hard (before or after): refused at reset");
        check(resetRefusal(copyOf("renewableResourceCapacityCost")
                                   .offset("renewableResourceCapacityCost", 5.0))
                              .empty() &&
                      resetRefusal(copyOf("renewableResourceCapacityCost")
                                           .clip("renewableResourceCapacityCost", false))
                              .empty() &&
                      resetRefusal(copyOf("projectDelayCost")
                                           .offset("projectDelayCost", 3.0)
                                           .clip("projectDelayCost", false))
                              .empty(),
              "allowed: a hard threshold offset, hard clip=false with offset 0, and the "
              "literal formula on the into_soft medium");
    }
    {
        // Random walk: incremental == a fresh calculator of the same assembly.
        ProjectJobSchedule s = buildRandomInstance(/*projects*/ 2,
                                                   /*standardPerProject*/ 6,
                                                   /*seed*/ 7,
                                                   /*delayRangeSize*/ 12);
        ScoreCalculator::prepare(s);
        DecomposedCalculator calculator;
        repeatedAssembly().into(calculator);
        optimaru::Editor<ProjectJobSchedule> editor(s, calculator);
        ProjectJobSchedule shadow = s;
        std::mt19937_64 rng(321);
        std::vector<int> movable;
        for (int a = 0; a < s.allocationCount(); ++a) {
            if (s.jobTypeOf(a) == JobType::STANDARD) movable.push_back(a);
        }
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        int mismatches = 0;
        int mediumSteps = 0;
        const int steps = 1500;
        for (int step = 0; step < steps; ++step) {
            const int a = movable[rng() % movable.size()];
            if (unit(rng) < 0.75) {
                editor.assign(a, unit(rng) < 0.10 ? -1 : static_cast<int>(rng() % s.value_count()));
            } else {
                const int b = movable[rng() % movable.size()];
                const int va = s.allocations[a].modeDelay;
                const int vb = s.allocations[b].modeDelay;
                editor.assign(a, vb);
                editor.assign(b, va);
            }
            for (int i = 0; i < s.allocationCount(); ++i)
                shadow.allocations[i].modeDelay = s.allocations[i].modeDelay;
            DecomposedCalculator fresh;
            repeatedAssembly().into(fresh);
            fresh.rebuild(shadow);
            const optimaru::Score full = fresh.score();
            const optimaru::Score incremental = editor.score();
            const LevelScores levels = calculator.level_scores();
            const LevelScores fullLevels = fresh.level_scores();
            if (fullLevels.medium != 0.0) ++mediumSteps;
            if (!optimaru::scores_agree(incremental, full) || levels.hard != fullLevels.hard ||
                levels.medium != fullLevels.medium || levels.soft != fullLevels.soft)
                ++mismatches;
        }
        check(mismatches == 0, std::to_string(steps) +
                                       " random moves with repeated, shifted components: "
                                       "incremental == fresh");
        check(mediumSteps > 0, "the walk visits medium states");
    }
    {
        ProjectJobSchedule s = buildRandomInstance(/*projects*/ 2,
                                                   /*standardPerProject*/ 5,
                                                   /*seed*/ 11,
                                                   /*delayRangeSize*/ 10);
        Solver::Config config;
        config.time_limit = std::chrono::seconds(2);
        config.step_limit = 5000;
        config.seed = 5;
        config.score_checks = optimaru::ScoreChecks::Full;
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
        check(!corrupted && s.score == scoreWith(fresh, s),
              "the reported score == a fresh recompute of the same assembly");
    }
    std::printf("\n");
}

}  // namespace

int main() {
    verifyAssemblyParity();
    verifyIncremental();
    verifySharedDates();
    verifyPartialAssemblies();
    verifyOverrides();
    verifyConstraintTotals();
    verifyFullAssertSolve();
    verifyRawCostsByHand();
    verifyCatalog();
    verifyMediumLevel();
    verifyMediumIncremental();
    verifyRepeatsAndOffsets();

    if (failures == 0) {
        std::printf("All project-job-scheduling plugin checks PASSED.\n");
        return 0;
    }
    std::printf("%d project-job-scheduling plugin check(s) FAILED.\n", failures);
    return 1;
}
