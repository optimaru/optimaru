// Tests of the constraint components and the assembly (mnt/constraints.hpp).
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
#include <vector>

#include "mnt/constraints.hpp"
#include "mnt/model/domain.hpp"
#include "mnt/score/calculation/score_calculator.hpp"
#include "mnt/solver.hpp"
#include "mnt_fixtures.hpp"
#include "mnt_reference.hpp"
#include "optimaru/solution/editor.hpp"

using namespace mnt;
using namespace mnt_test;

namespace {

using optimaru::testing::sameScore;
using optimaru::testing::throwsInvalid;

// Two crews over 8 weeks, no jobs.
MaintenanceSchedule makeBase() {
    MaintenanceSchedule s;
    s.fromDate = DAY_1;
    s.toDate = DAY_1 + 8 * 7;
    s.crews.push_back({"1", "Alpha crew"});
    s.crews.push_back({"2", "Beta crew"});
    return s;
}

int addJob(MaintenanceSchedule& s, int durationInDays, std::vector<std::string> tags = {},
           std::int64_t minStartDate = kNoDate, std::int64_t maxEndDate = kNoDate,
           std::int64_t idealEndDate = kNoDate) {
    Job job;
    job.id = std::to_string(s.jobs.size());
    job.name = "Job " + job.id;
    job.durationInDays = durationInDays;
    job.minStartDate = minStartDate;
    job.maxEndDate = maxEndDate;
    job.idealEndDate = idealEndDate;
    job.tags = std::move(tags);
    s.jobs.push_back(std::move(job));
    return static_cast<int>(s.jobs.size()) - 1;
}

Score scoreWith(DecomposedCalculator& calculator, MaintenanceSchedule& s) {
    calculator.rebuild(s);
    return calculator.score();
}

// Random assignments, some left out, against the recompute by hand.
void verifyAssemblyParity() {
    std::printf("== (a) Default assembly == the recompute by hand ==\n");
    MaintenanceSchedule s = buildRandomInstance(/*jobCount*/ 24, /*seed*/ 7);
    ScoreCalculator::prepare(s);

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);

    std::mt19937_64 rng(99);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    int mismatches = 0;
    const int rounds = 400;
    for (int round = 0; round < rounds; ++round) {
        for (Job& job : s.jobs) {
            job.crewDate = unit(rng) < 0.10 ? -1 : static_cast<int>(rng() % s.crewDateCount());
        }
        const Score plugin = scoreWith(calculator, s);
        const Score full = reference::score(s);
        if (!sameScore(plugin, full)) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @round %d: plugin=%s full=%s\n", round,
                            plugin.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(rounds) + " random assignments score identically");
    std::printf("\n");
}

// Every default constraint, one at weight 0 raised to 1 so that a wrong delta reaches the score.
ConstraintAssembly everyConstraint() {
    ConstraintAssembly assembly = defaultConstraints();
    for (const auto& row : defaultConstraints().info())
        if (!row.default_enabled) assembly.weight(row.name, 1.0);
    return assembly;
}

// Random changes, swaps and unassignments through the engine's Editor. A change is priced before it
// is made as well: the default constraints always are, which the speed of the search rests on.
void walk(const std::string& label, const std::function<ConstraintAssembly()>& assembly,
          bool always_previewed) {
    MaintenanceSchedule s = buildRandomInstance(/*jobCount*/ 24, /*seed*/ 7);
    ScoreCalculator::prepare(s);

    DecomposedCalculator calculator;
    assembly().into(calculator);
    optimaru::Editor<MaintenanceSchedule> editor(s, calculator);

    std::mt19937_64 rng(123);
    const int jobCount = static_cast<int>(s.jobs.size());
    const int value_count = s.crewDateCount();
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    int mismatches = 0;
    int previewMismatches = 0;
    int overlapping = 0;  // changes of date by a day or two, on the same crew
    const int steps = 3000;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
            const int job = static_cast<int>(rng() % jobCount);
            int value = (unit(rng) < 0.10) ? -1 : static_cast<int>(rng() % value_count);
            const int near = s.jobs[job].crewDate +
                             (static_cast<int>(rng() % 5) - 2) * static_cast<int>(s.crews.size());
            if (s.jobs[job].crewDate >= 0 && near >= 0 && near < value_count && rng() % 3 == 0) {
                value = near;
                ++overlapping;
            }
            Score previewed;
            const bool served = calculator.preview_change(job, value, previewed);
            editor.assign(job, value);
            if (served ? !sameScore(previewed, editor.score()) : always_previewed)
                ++previewMismatches;
        } else {
            const int a = static_cast<int>(rng() % jobCount);
            const int b = static_cast<int>(rng() % jobCount);
            const int va = s.jobs[a].crewDate;
            const int vb = s.jobs[b].crewDate;
            editor.assign(a, vb);
            editor.assign(b, va);
        }
        DecomposedCalculator fresh;
        assembly().into(fresh);
        const Score full = scoreWith(fresh, s);
        const Score incremental = editor.score();
        if (!sameScore(full, incremental)) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0,
          label + ": " + std::to_string(steps) + " random moves, incremental == full recompute");
    check(previewMismatches == 0 && overlapping > 100,
          label + ": a change is previewed at its score");
}

void verifyIncremental() {
    std::printf("== (b) Plugin incremental == full recompute ==\n");
    walk("the defaults", [] { return defaultConstraints(); }, /*always_previewed=*/true);
    walk("every constraint at a weight", everyConstraint, /*always_previewed=*/false);
    std::printf("\n");
}

void verifyPartialAssemblies() {
    std::printf("== (c) Single-component assemblies ==\n");

    {  // Two jobs over [Mon, Sat) on one crew: 5 days.
        MaintenanceSchedule s = makeBase();
        addJob(s, 5);
        addJob(s, 5);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        s.jobs[1].crewDate = s.crewDateOf(0, 0);
        const std::int64_t days = s.endDateFor(5, 0) - s.startDates[0];
        DecomposedCalculator calculator;
        calculator.emplace<CrewConflictCost>();
        checkScore("crewConflictCost alone", scoreWith(calculator, s), -days, 0.0);
    }
    {  // The same jobs on different crews.
        MaintenanceSchedule s = makeBase();
        addJob(s, 5);
        addJob(s, 5);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        s.jobs[1].crewDate = s.crewDateOf(0, 1);
        DecomposedCalculator calculator;
        calculator.emplace<CrewConflictCost>();
        checkScore("crewConflictCost silent across crews", scoreWith(calculator, s), 0, 0.0);
    }
    {  // The same jobs with one shared tag, 1'000 per day.
        MaintenanceSchedule s = makeBase();
        addJob(s, 5, {"Downtown"});
        addJob(s, 5, {"Downtown"});
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        s.jobs[1].crewDate = s.crewDateOf(0, 1);
        const std::int64_t days = s.endDateFor(5, 0) - s.startDates[0];
        DecomposedCalculator calculator;
        calculator.emplace<TagConflictCost>();
        checkScore("tagConflictCost alone", scoreWith(calculator, s), 0,
                   -1000.0 * static_cast<double>(days));
    }
    {  // Starts 3 days early.
        MaintenanceSchedule s = makeBase();
        addJob(s, 2, {}, /*minStartDate*/ DAY_1 + 3);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);  // starts on DAY_1
        DecomposedCalculator calculator;
        calculator.emplace<MinStartDateCost>();
        checkScore("minStartDateCost alone", scoreWith(calculator, s), -3, 0.0);
    }
    {  // Ends on DAY_1 + 2, one day after maxEndDate.
        MaintenanceSchedule s = makeBase();
        addJob(s, 2, {}, kNoDate, /*maxEndDate*/ DAY_1 + 1);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        DecomposedCalculator calculator;
        calculator.emplace<MaxEndDateCost>();
        checkScore("maxEndDateCost alone", scoreWith(calculator, s), -1, 0.0);
    }
    {  // Ends on DAY_1 + 2, 3 days before the ideal date.
        MaintenanceSchedule s = makeBase();
        addJob(s, 2, {}, kNoDate, kNoDate, /*idealEndDate*/ DAY_1 + 5);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        DecomposedCalculator calculator;
        calculator.emplace<BeforeIdealEndDateCost>();
        checkScore("beforeIdealEndDateCost alone", scoreWith(calculator, s), 0, -3.0);
    }
    {  // Ends one day after the ideal date.
        MaintenanceSchedule s = makeBase();
        addJob(s, 2, {}, kNoDate, kNoDate, /*idealEndDate*/ DAY_1 + 1);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        DecomposedCalculator calculator;
        calculator.emplace<AfterIdealEndDateCost>();
        checkScore("afterIdealEndDateCost alone", scoreWith(calculator, s), 0, -1000000.0);
    }
    std::printf("\n");
}

void verifyOverrides() {
    std::printf("== (d) Weight / level overrides ==\n");
    MaintenanceSchedule s = makeBase();
    addJob(s, 2, {}, /*minStartDate*/ DAY_1 + 3);
    ScoreCalculator::prepare(s);
    s.jobs[0].crewDate = s.crewDateOf(0, 0);

    {
        DecomposedCalculator calculator;
        calculator.emplace<MinStartDateCost>(10.0);
        checkScore("minStartDateCost re-weighted to 10", scoreWith(calculator, s), -30, 0.0);
    }
    {
        DecomposedCalculator calculator;
        auto component = std::make_unique<MinStartDateCost>();
        component->level = optimaru::Level::Soft;
        calculator.add(std::move(component));
        checkScore("minStartDateCost demoted to soft", scoreWith(calculator, s), 0, -3.0);
    }
    {
        // The square is taken of the 3 days, before the weight.
        DecomposedCalculator calculator;
        auto component = std::make_unique<MinStartDateCost>();
        component->exponent = 2.0;
        calculator.add(std::move(component));
        checkScore("minStartDateCost with exponent 2", scoreWith(calculator, s), -9, 0.0);
    }
    std::printf("\n");
}

void verifyConstraintTotals() {
    std::printf("== (e) constraintTotals() explains the score ==\n");
    MaintenanceSchedule s = buildRandomInstance(/*jobCount*/ 16, /*seed*/ 13);
    ScoreCalculator::prepare(s);
    std::mt19937_64 rng(5);
    for (Job& job : s.jobs) job.crewDate = static_cast<int>(rng() % s.crewDateCount());

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    const Score score = scoreWith(calculator, s);

    double hard = 0.0;
    double soft = 0.0;
    for (const optimaru::ConstraintTotal& total : calculator.constraint_totals())
        (total.is_hard ? hard : soft) += total.cost;
    check(std::fabs(-hard - static_cast<double>(score.hard)) < 1e-9 &&
                  std::fabs(-soft - score.soft) < 1e-6,
          "per-constraint totals sum to the reported score");
    std::printf("\n");
}

void verifyFullAssertSolve() {
    std::printf("== (f) FULL_ASSERT plugin solve ==\n");
    MaintenanceSchedule s = buildRandomInstance(/*jobCount*/ 16, /*seed*/ 11);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.step_limit = 5000;
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    config.ruin_recreate_unimproved_step_trigger = 200;
    config.ruin_recreate_polish_steps = 100;

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);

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
        const Score recomputed = ScoreCalculator::score(s);
        check(sameScore(s.score, recomputed), "plugin-reported score == full recompute");
    }
    std::printf("\n");
}

void verifyAssemblyBuilder() {
    std::printf("== (g) defaultConstraints() builder ==\n");
    MaintenanceSchedule s = buildRandomInstance(/*jobCount*/ 16, /*seed*/ 21);
    ScoreCalculator::prepare(s);
    std::mt19937_64 rng(8);
    for (Job& job : s.jobs) job.crewDate = static_cast<int>(rng() % s.crewDateCount());

    // maxEndDateCost on soft, afterIdealEndDateCost at weight 2, no beforeIdealEndDateCost.
    DecomposedCalculator byHand;
    {
        byHand.emplace<CrewConflictCost>();
        byHand.emplace<MinStartDateCost>();
        auto maxEnd = std::make_unique<MaxEndDateCost>();
        maxEnd->level = optimaru::Level::Soft;
        byHand.add(std::move(maxEnd));
        byHand.emplace<AfterIdealEndDateCost>(2.0);
        byHand.emplace<TagConflictCost>();
    }
    const Score expected = scoreWith(byHand, s);

    // The same three edits by name.
    DecomposedCalculator built;
    defaultConstraints()
            .soft("maxEndDateCost")
            .weight("afterIdealEndDateCost", 2)
            .drop("beforeIdealEndDateCost")
            .into(built);
    check(sameScore(scoreWith(built, s), expected),
          "named edits == the same assembly listed by hand");

    // A misspelt name is an error.
    bool threw = false;
    try {
        defaultConstraints().weight("tagConflictCosts", 4);  // trailing s
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    check(threw, "an unknown name is refused (std::invalid_argument)");

    DecomposedCalculator isolated;
    defaultConstraints().only({"crewConflictCost"}).into(isolated);
    DecomposedCalculator crewOnly;
    crewOnly.emplace<CrewConflictCost>();
    check(sameScore(scoreWith(isolated, s), scoreWith(crewOnly, s)),
          "only() scores exactly the named constraint");
    std::printf("\n");
}

// Raw costs by hand, one violating and one clean case per constraint. The date constraints have one
// cost per (start date, crew) cell, the two conflict constraints one total.
DecomposedCalculator::ConstraintCosts rawCosts(MaintenanceSchedule& schedule,
                                               const std::string& name) {
    ScoreCalculator::prepare(schedule);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(schedule);
    calculator.score();
    for (const auto& entry : calculator.constraint_costs()) {
        if (entry.name == name) return entry;
    }
    throw std::logic_error("no constraint named " + name);
}

// `value` in cell `crewDate`, 0 everywhere else.
std::vector<double> oneCell(const MaintenanceSchedule& schedule, int crewDate, double value) {
    std::vector<double> costs(static_cast<std::size_t>(schedule.crewDateCount()), 0.0);
    costs[static_cast<std::size_t>(crewDate)] = value;
    return costs;
}

void verifyRawCostsByHand() {
    std::printf("== (h) Raw costs by hand, positive and zero ==\n");
    {
        // Both jobs run [DAY_1, DAY_1 + 5) on crew 0, Monday to Saturday: 5 days of overlap.
        MaintenanceSchedule s = makeBase();
        addJob(s, 5);
        addJob(s, 5);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        s.jobs[1].crewDate = s.crewDateOf(0, 0);
        const auto entry = rawCosts(s, "crewConflictCost");
        check(entry.is_global && entry.unit_costs == std::vector<double>{5.0},
              "crewConflictCost: [5] (same crew, 5 shared days)");
    }
    {
        // The same two jobs on different crews.
        MaintenanceSchedule s = makeBase();
        addJob(s, 5);
        addJob(s, 5);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        s.jobs[1].crewDate = s.crewDateOf(0, 1);
        check(rawCosts(s, "crewConflictCost").unit_costs == std::vector<double>{0.0},
              "crewConflictCost: [0] on different crews");
    }
    {
        // One shared day x 2 shared tags = 2.
        MaintenanceSchedule s = makeBase();
        addJob(s, 1, {"Downtown", "Park"});
        addJob(s, 1, {"Park", "Downtown", "Airport"});
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        s.jobs[1].crewDate = s.crewDateOf(0, 1);
        const auto entry = rawCosts(s, "tagConflictCost");
        check(entry.is_global && entry.unit_costs == std::vector<double>{2.0},
              "tagConflictCost: [2] (2 shared tags x 1 day)");
    }
    {
        // The second job runs the day after.
        MaintenanceSchedule s = makeBase();
        addJob(s, 1, {"Downtown"});
        addJob(s, 1, {"Downtown"});
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        s.jobs[1].crewDate = s.crewDateOf(1, 1);
        check(rawCosts(s, "tagConflictCost").unit_costs == std::vector<double>{0.0},
              "tagConflictCost: [0] on consecutive days");
    }
    {
        // 3 days before minStartDate.
        MaintenanceSchedule s = makeBase();
        addJob(s, 2, {}, /*minStartDate*/ DAY_1 + 3);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 1);
        check(rawCosts(s, "minStartDateCost").unit_costs == oneCell(s, s.crewDateOf(0, 1), 3.0),
              "minStartDateCost: 3 in the job's cell, 0 elsewhere");
    }
    {
        // Starts on its minStartDate.
        MaintenanceSchedule s = makeBase();
        addJob(s, 2, {}, /*minStartDate*/ DAY_1);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        check(rawCosts(s, "minStartDateCost").unit_costs == oneCell(s, s.crewDateOf(0, 0), 0.0),
              "minStartDateCost: all 0 when starting on minStartDate");
    }
    {
        // Ends on DAY_1 + 2, one day after maxEndDate.
        MaintenanceSchedule s = makeBase();
        addJob(s, 2, {}, kNoDate, /*maxEndDate*/ DAY_1 + 1);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        check(rawCosts(s, "maxEndDateCost").unit_costs == oneCell(s, s.crewDateOf(0, 0), 1.0),
              "maxEndDateCost: 1 in the job's cell, 0 elsewhere");
    }
    {
        // Ends on its maxEndDate.
        MaintenanceSchedule s = makeBase();
        addJob(s, 2, {}, kNoDate, /*maxEndDate*/ DAY_1 + 2);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        check(rawCosts(s, "maxEndDateCost").unit_costs == oneCell(s, s.crewDateOf(0, 0), 0.0),
              "maxEndDateCost: all 0 when ending on maxEndDate");
    }
    {
        // Ends on DAY_1 + 2, 3 days before the ideal date.
        MaintenanceSchedule s = makeBase();
        addJob(s, 2, {}, kNoDate, kNoDate, /*idealEndDate*/ DAY_1 + 5);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        check(rawCosts(s, "beforeIdealEndDateCost").unit_costs ==
                      oneCell(s, s.crewDateOf(0, 0), 3.0),
              "beforeIdealEndDateCost: 3 in the job's cell, 0 elsewhere");
        check(rawCosts(s, "afterIdealEndDateCost").unit_costs ==
                      oneCell(s, s.crewDateOf(0, 0), 0.0),
              "afterIdealEndDateCost: all 0 when ending early");
    }
    {
        // Ends on DAY_1 + 2, one day after the ideal date.
        MaintenanceSchedule s = makeBase();
        addJob(s, 2, {}, kNoDate, kNoDate, /*idealEndDate*/ DAY_1 + 1);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        check(rawCosts(s, "afterIdealEndDateCost").unit_costs ==
                      oneCell(s, s.crewDateOf(0, 0), 1.0),
              "afterIdealEndDateCost: 1 in the job's cell, 0 elsewhere");
        check(rawCosts(s, "beforeIdealEndDateCost").unit_costs ==
                      oneCell(s, s.crewDateOf(0, 0), 0.0),
              "beforeIdealEndDateCost: all 0 when ending late");
    }
    {
        // Ends on its ideal date.
        MaintenanceSchedule s = makeBase();
        addJob(s, 2, {}, kNoDate, kNoDate, /*idealEndDate*/ DAY_1 + 2);
        ScoreCalculator::prepare(s);
        s.jobs[0].crewDate = s.crewDateOf(0, 0);
        const std::vector<double> zero = oneCell(s, s.crewDateOf(0, 0), 0.0);
        check(rawCosts(s, "beforeIdealEndDateCost").unit_costs == zero &&
                      rawCosts(s, "afterIdealEndDateCost").unit_costs == zero,
              "before/afterIdealEndDateCost: all 0 when ending on the ideal "
              "date");
    }
    std::printf("\n");
}

// The default levels and weights, and the guards on level and weight.
void verifyCatalog() {
    std::printf("== (i) Catalog and guards ==\n");
    using optimaru::Level;
    const auto rows = defaultConstraints().info();
    auto rowIs = [&rows](const char* name, Level level, double weight, bool is_global) {
        const auto row = std::find_if(rows.begin(), rows.end(),
                                      [&](const auto& r) { return r.name == name; });
        check(row != rows.end() && row->default_level == level && row->default_weight == weight &&
                      row->level_flippable && !row->reward && row->is_global == is_global &&
                      row->default_enabled,
              std::string("info(): ") + name);
    };
    rowIs("minStartDateCost", Level::Hard, 1.0, false);
    rowIs("maxEndDateCost", Level::Hard, 1.0, false);
    rowIs("beforeIdealEndDateCost", Level::Soft, 1.0, false);
    rowIs("afterIdealEndDateCost", Level::Soft, 1000000.0, false);
    rowIs("crewConflictCost", Level::Hard, 1.0, true);
    rowIs("tagConflictCost", Level::Soft, 1000.0, true);
    check(!throwsInvalid([] { defaultConstraints().soft("crewConflictCost"); }) &&
                  !throwsInvalid([] { defaultConstraints().hard("tagConflictCost"); }) &&
                  !throwsInvalid([] { defaultConstraints().hard("afterIdealEndDateCost"); }),
          "every level flips both ways");
    check(throwsInvalid([] { defaultConstraints().weight("tagConflictCost", -2.0); }),
          "a negative weight is refused");
    check(throwsInvalid([] { defaultConstraints().exponent("maxEndDateCost", 0.0); }),
          "a non-positive exponent is refused");
    std::printf("\n");
}

// A copy of a default component, for add_instances(): the way the Python bindings build a repeated
// pick.
ConstraintAssembly copyOf(const std::string& name) {
    ConstraintAssembly copy = defaultConstraints();
    copy.only({name});
    return copy;
}

// Two 5-day jobs from DAY_1 on crew 0 with one shared tag: crew conflict 5 and tag conflict 5. Job
// 0 may start on DAY_1 + 3 at the earliest: min start 3 on cell (date 0, crew 0) and 0 on the other
// 79 (40 working days x 2 crews).
MaintenanceSchedule repeatInstance() {
    MaintenanceSchedule s = makeBase();
    addJob(s, 5, {"Downtown"}, /*minStartDate*/ DAY_1 + 3);
    addJob(s, 5, {"Downtown"});
    ScoreCalculator::prepare(s);
    s.jobs[0].crewDate = s.crewDateOf(0, 0);
    s.jobs[1].crewDate = s.crewDateOf(0, 0);
    return s;
}

// The defaults, two of them with a threshold, plus repeats of per-cell and global constraints:
// literal offsets on soft, thresholds, fractional weights, a negative offset and two repeats on the
// other level.
ConstraintAssembly repeatedAssembly() {
    ConstraintAssembly assembly = defaultConstraints();
    assembly.offset("afterIdealEndDateCost", 2.0);
    assembly.offset("crewConflictCost", 1.0);
    assembly.add_instances(std::move(copyOf("crewConflictCost")
                                             .soft("crewConflictCost")
                                             .offset("crewConflictCost", 1.0)
                                             .clip("crewConflictCost", false)));
    assembly.add_instances(std::move(copyOf("minStartDateCost")
                                             .soft("minStartDateCost")
                                             .weight("minStartDateCost", 2.0)
                                             .offset("minStartDateCost", 1.0)
                                             .clip("minStartDateCost", false)));
    assembly.add_instances(std::move(copyOf("tagConflictCost")
                                             .weight("tagConflictCost", 0.25)
                                             .exponent("tagConflictCost", 2.0)
                                             .offset("tagConflictCost", 3.0)));
    assembly.add_instances(std::move(copyOf("beforeIdealEndDateCost")
                                             .weight("beforeIdealEndDateCost", 0.5)
                                             .offset("beforeIdealEndDateCost", -2.0)));
    assembly.add_instances(copyOf("crewConflictCost"));
    assembly.add_instances(std::move(copyOf("maxEndDateCost")
                                             .soft("maxEndDateCost")
                                             .weight("maxEndDateCost", 1.5)
                                             .offset("maxEndDateCost", 1.0)
                                             .clip("maxEndDateCost", false)));
    assembly.add_instances(std::move(copyOf("tagConflictCost")
                                             .hard("tagConflictCost")
                                             .weight("tagConflictCost", 2.0)
                                             .offset("tagConflictCost", 4.0)));
    return assembly;
}

void verifyRepeatsAndOffsets() {
    std::printf("== (j) Repeated components, offset / clip ==\n");
    {
        MaintenanceSchedule s = repeatInstance();
        check(s.crewDateCount() == 80, "80 (start date, crew) cells");
        ConstraintAssembly assembly = copyOf("crewConflictCost");
        assembly.add_instances(std::move(copyOf("crewConflictCost")
                                                 .weight("crewConflictCost", 2.0)
                                                 .exponent("crewConflictCost", 2.0)));
        DecomposedCalculator calculator;
        assembly.into(calculator);
        checkScore("crew conflict + 2 x crew conflict^2: -(5 + 50)", scoreWith(calculator, s), -55,
                   0.0);
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 2 && entries[0].unit_costs == entries[1].unit_costs &&
                      entries[0].unit_costs.size() == 1 && entries[1].weight == 2.0 &&
                      entries[1].exponent == 2.0 && entries[1].default_weight == 1.0,
              "two global instances, the same total, each with its own knobs");
    }
    {
        MaintenanceSchedule s = repeatInstance();
        ConstraintAssembly assembly = copyOf("minStartDateCost");
        assembly.add_instances(std::move(copyOf("minStartDateCost")
                                                 .weight("minStartDateCost", 3.0)
                                                 .exponent("minStartDateCost", 2.0)));
        DecomposedCalculator calculator;
        assembly.into(calculator);
        checkScore("min start + 3 x min start^2 per cell: -(3 + 27)", scoreWith(calculator, s), -30,
                   0.0);
    }
    {
        // Soft: the default 1000 x 5. Hard: 2 x (5 - 1).
        MaintenanceSchedule s = repeatInstance();
        ConstraintAssembly assembly = copyOf("tagConflictCost");
        assembly.add_instances(std::move(copyOf("tagConflictCost")
                                                 .hard("tagConflictCost")
                                                 .weight("tagConflictCost", 2.0)
                                                 .offset("tagConflictCost", 1.0)));
        DecomposedCalculator calculator;
        assembly.into(calculator);
        checkScore("soft tag conflict + a hard repeat beyond 1: -8hard", scoreWith(calculator, s),
                   -8, -5000.0);
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 2 && entries[0].level == optimaru::Level::Soft &&
                      entries[1].level == optimaru::Level::Hard &&
                      entries[1].default_level == optimaru::Level::Soft,
              "the repeat reports its own level, the default stays soft");
    }
    {
        // The soft literal repeat: 0.5 x (3 - 1) on the early cell, 0.5 x (0 - 1) on the 79 others.
        MaintenanceSchedule s = repeatInstance();
        ConstraintAssembly assembly = copyOf("minStartDateCost");
        assembly.add_instances(std::move(copyOf("minStartDateCost")
                                                 .soft("minStartDateCost")
                                                 .weight("minStartDateCost", 0.5)
                                                 .offset("minStartDateCost", 1.0)
                                                 .clip("minStartDateCost", false)));
        DecomposedCalculator calculator;
        assembly.into(calculator);
        checkScore("hard min start + a soft literal repeat: -(1 - 39.5)soft",
                   scoreWith(calculator, s), -3, 38.5);
    }
    {
        MaintenanceSchedule s = repeatInstance();
        DecomposedCalculator threshold;
        copyOf("minStartDateCost").offset("minStartDateCost", 1.0).into(threshold);
        checkScore("threshold offset 1: max(0, 3 - 1)", scoreWith(threshold, s), -2, 0.0);
        // The 79 empty cells are rewarded 1 each.
        DecomposedCalculator literal;
        copyOf("minStartDateCost")
                .soft("minStartDateCost")
                .offset("minStartDateCost", 1.0)
                .clip("minStartDateCost", false)
                .into(literal);
        checkScore("soft literal offset 1: (3 - 1) + 79 x (0 - 1), every cell",
                   scoreWith(literal, s), 0, 77.0);
        DecomposedCalculator negative;
        copyOf("minStartDateCost").offset("minStartDateCost", -2.0).into(negative);
        checkScore("threshold offset -2 adds to the non-zero cell only", scoreWith(negative, s), -5,
                   0.0);
        DecomposedCalculator negativeLiteral;
        copyOf("minStartDateCost")
                .soft("minStartDateCost")
                .offset("minStartDateCost", -2.0)
                .clip("minStartDateCost", false)
                .into(negativeLiteral);
        checkScore("soft literal offset -2 adds to every cell: 5 + 79 x 2",
                   scoreWith(negativeLiteral, s), 0, -163.0);
        // Hard rounds per cell: (3 - 0.5) x 3 = 7.5 -> 8. The empty cells stay 0.
        DecomposedCalculator hard;
        copyOf("minStartDateCost")
                .weight("minStartDateCost", 3.0)
                .offset("minStartDateCost", 0.5)
                .into(hard);
        checkScore("hard threshold offset 0.5 at weight 3, rounded per cell", scoreWith(hard, s),
                   -8, 0.0);
        // Soft is not rounded: 7.5 - 79 x 1.5.
        DecomposedCalculator soft;
        copyOf("minStartDateCost")
                .soft("minStartDateCost")
                .weight("minStartDateCost", 3.0)
                .offset("minStartDateCost", 0.5)
                .clip("minStartDateCost", false)
                .into(soft);
        checkScore("soft literal offset 0.5 at weight 3: -(7.5 - 118.5)", scoreWith(soft, s), 0,
                   111.0);
        DecomposedCalculator tagThreshold;
        copyOf("tagConflictCost").offset("tagConflictCost", 2.0).into(tagThreshold);
        checkScore("tag threshold offset 2: 1000 x (5 - 2)", scoreWith(tagThreshold, s), 0,
                   -3000.0);
        DecomposedCalculator tagLiteral;
        copyOf("tagConflictCost")
                .offset("tagConflictCost", 8.0)
                .clip("tagConflictCost", false)
                .into(tagLiteral);
        checkScore("tag literal offset 8: 1000 x (5 - 8), a reward", scoreWith(tagLiteral, s), 0,
                   3000.0);
    }
    {
        // On hard the literal formula with an offset is refused at reset, for either sign and any
        // setter order: +1 would reward the 79 empty cells and hide the early start, -1 would
        // charge cells without a violation.
        auto refusal = [](const std::string& name) {
            return "Constraint '" + name +
                   "' cannot use clip=false with a non-zero offset on a level "
                   "that counts toward the hard score (hard 0 must mean no "
                   "violation)";
        };
        auto resetRefusal = [](ConstraintAssembly assembly) {
            MaintenanceSchedule s = repeatInstance();
            DecomposedCalculator calculator;
            assembly.into(calculator);
            try {
                scoreWith(calculator, s);
            } catch (const std::logic_error& error) {
                return std::string(error.what());
            }
            return std::string();
        };
        check(resetRefusal(copyOf("minStartDateCost")
                                   .offset("minStartDateCost", 1.0)
                                   .clip("minStartDateCost", false)) ==
                              refusal("minStartDateCost") &&
                      resetRefusal(copyOf("minStartDateCost")
                                           .clip("minStartDateCost", false)
                                           .offset("minStartDateCost", -1.0)) ==
                              refusal("minStartDateCost"),
              "min start literal offset +-1 on hard: refused at reset");
        check(resetRefusal(copyOf("crewConflictCost")
                                   .offset("crewConflictCost", 1.0)
                                   .clip("crewConflictCost", false)) == refusal("crewConflictCost"),
              "crew conflict (a global) literal offset on hard: refused at reset");
        check(resetRefusal(copyOf("tagConflictCost")
                                   .offset("tagConflictCost", 8.0)
                                   .clip("tagConflictCost", false)
                                   .hard("tagConflictCost")) == refusal("tagConflictCost"),
              "tag literal offset moved to hard afterwards: refused at reset");
        ConstraintAssembly repeated = copyOf("minStartDateCost");
        repeated.add_instances(std::move(copyOf("minStartDateCost")
                                                 .offset("minStartDateCost", 1.0)
                                                 .clip("minStartDateCost", false)));
        check(resetRefusal(std::move(repeated)) == refusal("minStartDateCost"),
              "a hard literal repeat next to the default: refused at reset");
        check(resetRefusal(copyOf("minStartDateCost").offset("minStartDateCost", 1.0)).empty() &&
                      resetRefusal(copyOf("minStartDateCost").clip("minStartDateCost", false))
                              .empty() &&
                      resetRefusal(copyOf("minStartDateCost")
                                           .offset("minStartDateCost", 1.0)
                                           .clip("minStartDateCost", false)
                                           .soft("minStartDateCost"))
                              .empty(),
              "min start: a threshold offset or clip=false with offset 0 on "
              "hard, and the literal offset on soft, are allowed");
    }
    {
        // Random walk: incremental == a fresh calculator of the same assembly.
        MaintenanceSchedule s = buildRandomInstance(/*jobCount*/ 24, /*seed*/ 7);
        ScoreCalculator::prepare(s);
        DecomposedCalculator calculator;
        repeatedAssembly().into(calculator);
        optimaru::Editor<MaintenanceSchedule> editor(s, calculator);
        std::mt19937_64 rng(321);
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        const int jobCount = static_cast<int>(s.jobs.size());
        const int value_count = s.crewDateCount();
        int mismatches = 0;
        double drift = 0.0;
        const int steps = 3000;
        for (int step = 0; step < steps; ++step) {
            if (unit(rng) < 0.75) {
                const int job = static_cast<int>(rng() % jobCount);
                const int value = unit(rng) < 0.10 ? -1 : static_cast<int>(rng() % value_count);
                editor.assign(job, value);
            } else {
                const int a = static_cast<int>(rng() % jobCount);
                const int b = static_cast<int>(rng() % jobCount);
                const int va = s.jobs[a].crewDate;
                const int vb = s.jobs[b].crewDate;
                editor.assign(a, vb);
                editor.assign(b, va);
            }
            MaintenanceSchedule shadow = s;
            DecomposedCalculator fresh;
            repeatedAssembly().into(fresh);
            const Score full = scoreWith(fresh, shadow);
            const Score incremental = editor.score();
            drift = std::max(drift, std::fabs(full.soft - incremental.soft));
            // As ScoreChecks::Full compares: hard exact, soft within 1e-6 (fractional weights leave
            // rounding errors).
            if (!optimaru::scores_agree(incremental, full)) {
                if (++mismatches <= 3) {
                    std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                                incremental.str().c_str(), full.str().c_str());
                }
            }
        }
        std::printf("    largest soft drift %.3g\n", drift);
        check(mismatches == 0, std::to_string(steps) +
                                       " random moves with repeated, shifted components on both "
                                       "levels: incremental == fresh");
    }
    {
        MaintenanceSchedule s = buildRandomInstance(/*jobCount*/ 16, /*seed*/ 11);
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
        check(!corrupted && optimaru::scores_agree(s.score, scoreWith(fresh, s)),
              "the reported score == a fresh recompute of the same assembly");
    }
    std::printf("\n");
}

}  // namespace

int main() {
    verifyAssemblyParity();
    verifyIncremental();
    verifyPartialAssemblies();
    verifyOverrides();
    verifyConstraintTotals();
    verifyFullAssertSolve();
    verifyAssemblyBuilder();
    verifyRawCostsByHand();
    verifyCatalog();
    verifyRepeatsAndOffsets();

    if (failures == 0) {
        std::printf("All maintenance-scheduling plugin checks PASSED.\n");
        return 0;
    }
    std::printf("%d maintenance-scheduling plugin check(s) FAILED.\n", failures);
    return 1;
}
