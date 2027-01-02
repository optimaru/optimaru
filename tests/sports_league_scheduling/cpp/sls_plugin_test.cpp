// Tests of the constraint components and the assembly (sls/constraints.hpp).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "sls/constraints.hpp"
#include "sls/model/domain.hpp"
#include "sls/score/calculation/score_calculator.hpp"
#include "sls/solver.hpp"
#include "sls_fixtures.hpp"
#include "sls_reference.hpp"
#include "optimaru/solution/editor.hpp"

using namespace sls;
using namespace sls_test;

namespace {

using optimaru::testing::sameScore;
using optimaru::testing::throwsInvalid;

Score scoreWith(DecomposedCalculator& calculator, LeagueSchedule& s) {
    ScoreCalculator::prepare(s);  // idempotent; the components require it
    calculator.rebuild(s);
    return calculator.score();
}

void verifyAssemblyParity() {
    std::printf("== (a) Default assembly == the reference, which uses no component ==\n");
    LeagueSchedule s = buildRandomInstance(/*matches*/ 30, /*seed*/ 7);
    ScoreCalculator::prepare(s);

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);

    std::mt19937_64 rng(99);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    int mismatches = 0;
    const int rounds = 500;
    for (int round = 0; round < rounds; ++round) {
        for (Match& match : s.matches) {
            match.round = unit(rng) < 0.10 ? -1 : static_cast<int>(rng() % s.roundCount());
        }
        const Score plugin = scoreWith(calculator, s);
        const Score full = reference::score(s);
        if (!sameScore(plugin, full)) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @round %d: plugin=%s reference=%s\n", round,
                            plugin.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(rounds) + " random assignments score identically");
    std::printf("\n");
}

void verifyIncremental() {
    std::printf("== (b) Every constraint, incremental == a fresh assembly ==\n");
    LeagueSchedule s = buildRandomInstance(/*matches*/ 30, /*seed*/ 7);
    ScoreCalculator::prepare(s);

    DecomposedCalculator calculator;
    everyConstraint().into(calculator);
    optimaru::Editor<LeagueSchedule> editor(s, calculator);
    LeagueSchedule shadow = s;

    std::mt19937_64 rng(123);
    const int matchCount = s.matchCount();
    const int value_count = s.roundCount();
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    int mismatches = 0;
    int previewMismatches = 0;
    int near = 0;  // changes to a round next to the one the match is in
    const int steps = 3000;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
            const int match = static_cast<int>(rng() % matchCount);
            int value = (unit(rng) < 0.10) ? -1 : static_cast<int>(rng() % value_count);
            const int next = s.matches[match].round + (rng() % 2 == 0 ? 1 : -1);
            if (s.matches[match].round >= 0 && next >= 0 && next < value_count && rng() % 3 == 0) {
                value = next;
                ++near;
            }
            Score previewed;
            const bool served = calculator.preview_change(match, value, previewed);
            editor.assign(match, value);
            if (!served || !sameScore(previewed, editor.score())) ++previewMismatches;
        } else {
            const int a = static_cast<int>(rng() % matchCount);
            const int b = static_cast<int>(rng() % matchCount);
            const int va = s.matches[a].round;
            const int vb = s.matches[b].round;
            editor.assign(a, vb);
            editor.assign(b, va);
        }
        for (int i = 0; i < matchCount; ++i) shadow.matches[i].round = s.matches[i].round;
        DecomposedCalculator fresh;
        everyConstraint().into(fresh);
        const Score full = scoreWith(fresh, shadow);
        const Score incremental = editor.score();
        if (!sameScore(full, incremental)) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(steps) + " random moves, incremental == full recompute");
    check(previewMismatches == 0 && near > 100, "every change previewed at its score");
    std::printf("\n");
}

void verifyOverrides() {
    std::printf("== (c) Weight / level overrides ==\n");
    LeagueSchedule s = makeBaseContiguous(4, 2);
    addMatch(s, 0, 1, 0);
    addMatch(s, 0, 1, 0);

    {
        DecomposedCalculator calculator;
        calculator.emplace<TeamConflictCost>(10.0);
        checkScore("teamConflictCost re-weighted to 10", scoreWith(calculator, s), -10, 0.0);
    }
    {
        DecomposedCalculator calculator;
        auto component = std::make_unique<TeamConflictCost>();
        component->level = optimaru::Level::Soft;
        calculator.add(std::move(component));
        checkScore("teamConflictCost demoted to soft", scoreWith(calculator, s), 0, -1.0);
    }
    {
        // Three matches in the round make 3 pairs. The square is taken before the weight.
        LeagueSchedule three = makeBaseContiguous(4, 2);
        addMatch(three, 0, 1, 0);
        addMatch(three, 0, 1, 0);
        addMatch(three, 0, 1, 0);
        DecomposedCalculator calculator;
        auto component = std::make_unique<TeamConflictCost>();
        component->exponent = 2.0;
        calculator.add(std::move(component));
        checkScore("teamConflictCost with exponent 2", scoreWith(calculator, three), -9, 0.0);
    }
    std::printf("\n");
}

void verifyConstraintTotals() {
    std::printf("== (d) constraintTotals() explains the score ==\n");
    LeagueSchedule s = buildRandomInstance(/*matches*/ 24, /*seed*/ 13);
    ScoreCalculator::prepare(s);
    std::mt19937_64 rng(5);
    for (Match& match : s.matches) match.round = static_cast<int>(rng() % s.roundCount());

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
    check(calculator.constraint_totals().size() == defaultConstraints().info().size(),
          "one total per assembled component");
    std::printf("\n");
}

void verifyFullAssertSolve() {
    std::printf("== (e) FULL_ASSERT solve, every constraint and every move ==\n");
    LeagueSchedule s = buildRandomInstance(/*matches*/ 20, /*seed*/ 11);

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
        check(sameScore(s.score, scoreWith(fresh, s)), "the reported score == a fresh assembly's");
    }
    std::printf("\n");
}

void verifyAssemblyBuilder() {
    std::printf("== (f) defaultConstraints() named edits ==\n");
    LeagueSchedule s = buildRandomInstance(/*matches*/ 24, /*seed*/ 21);
    ScoreCalculator::prepare(s);
    std::mt19937_64 rng(17);
    for (Match& match : s.matches) match.round = static_cast<int>(rng() % s.roundCount());

    // teamConflictCost on soft, twice the classic weight, nothing else.
    DecomposedCalculator byHand;
    {
        auto teamConflict = std::make_unique<TeamConflictCost>();
        teamConflict->level = optimaru::Level::Soft;
        byHand.add(std::move(teamConflict));
        byHand.emplace<WorkdayClassicMatchesCost>(2.0 * WorkdayClassicMatchesCost::kDefaultWeight);
    }
    const Score expected = scoreWith(byHand, s);

    // The same by name.
    DecomposedCalculator built;
    defaultConstraints()
            .soft("teamConflictCost")
            .weight("workdayClassicMatchesCost", 2.0 * WorkdayClassicMatchesCost::kDefaultWeight)
            .only({"teamConflictCost", "workdayClassicMatchesCost", "awayToEndHopCost"})
            .drop("awayToEndHopCost")
            .into(built);
    check(sameScore(scoreWith(built, s), expected),
          "named edits == the same assembly listed by hand");

    // A name without the Cost suffix is unknown.
    check(throwsInvalid([] { defaultConstraints().weight("workdayClassicMatches", 2); }),
          "a registry name without its Cost suffix is unknown (throws)");

    DecomposedCalculator isolated;
    defaultConstraints().only({"teamConflictCost"}).into(isolated);
    const Score hardOnly = scoreWith(isolated, s);
    check(hardOnly.soft == 0.0 && hardOnly.hard != 0, "only() scores exactly the named constraint");
    std::printf("\n");
}

// Raw costs by hand, one violating and one clean case per constraint: one cost per round position
// for the per-round constraints, one total for the others. The distances are dist(a, b) = 10
// * (a + 1) + (b + 1).
std::vector<double> rawCosts(LeagueSchedule& schedule, const std::string& name) {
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

void checkRaw(LeagueSchedule& schedule, const std::string& name,
              const std::vector<double>& expected, const std::string& label) {
    check(rawCosts(schedule, name) == expected, name + ": " + label);
}

void verifyRawCostsByHand() {
    std::printf("== (g) Raw costs by hand, positive and zero ==\n");
    {  // (0,1), (0,1), (1,2) on one index: every pair shares a team.
        LeagueSchedule s = makeBaseContiguous(4, 2);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 2, 0);
        checkRaw(s, "teamConflictCost", {3.0}, "{3} (three sharing pairs)");
    }
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        addMatch(s, 0, 1, 0);
        addMatch(s, 2, 3, 0);
        checkRaw(s, "teamConflictCost", {0.0}, "{0} (disjoint teams)");
    }
    {  // Team 0 at home on indices 0..4: one run of 5, charged in full.
        LeagueSchedule s = makeBaseContiguous(4, 5);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 1);
        addMatch(s, 0, 3, 2);
        addMatch(s, 0, 1, 3);
        addMatch(s, 0, 2, 4);
        checkRaw(s, "consecutiveHomeMatchesCost", {5.0}, "{5} (the whole run of 5)");
    }
    {  // A run of 3 is free.
        LeagueSchedule s = makeBaseContiguous(4, 5);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 1);
        addMatch(s, 0, 3, 2);
        checkRaw(s, "consecutiveHomeMatchesCost", {0.0}, "{0} (run of 3)");
    }
    {  // Team 0 away on indices 0..3: one run of 4.
        LeagueSchedule s = makeBaseContiguous(4, 5);
        addMatch(s, 1, 0, 0);
        addMatch(s, 2, 0, 1);
        addMatch(s, 3, 0, 2);
        addMatch(s, 1, 0, 3);
        checkRaw(s, "consecutiveAwayMatchesCost", {4.0}, "{4} (run of 4)");
    }
    {  // Away on 0, 1, 3, 4: the gap on index 2 splits it into two runs of 2.
        LeagueSchedule s = makeBaseContiguous(4, 5);
        addMatch(s, 1, 0, 0);
        addMatch(s, 2, 0, 1);
        addMatch(s, 3, 0, 3);
        addMatch(s, 1, 0, 4);
        checkRaw(s, "consecutiveAwayMatchesCost", {0.0}, "{0} (split by a gap)");
    }
    {  // (0,1) on 0 and two reversed matches on 1: once.
        LeagueSchedule s = makeBaseContiguous(3, 3);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 0, 1);
        addMatch(s, 1, 0, 1);
        checkRaw(s, "repeatMatchOnNextDayCost", {1.0}, "{1} (once per match)");
    }
    {  // The reversed match two indices later.
        LeagueSchedule s = makeBaseContiguous(3, 3);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 0, 2);
        checkRaw(s, "repeatMatchOnNextDayCost", {0.0}, "{0} (two apart)");
    }
    {  // Two matches on the first index: d(1,0) + d(3,2) = 21 + 43.
        LeagueSchedule s = makeBaseContiguous(4, 3);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 2, 3, 0);
        addMatch(s, 0, 2, 1);
        checkRaw(s, "startToAwayHopCost", {64.0, 0.0, 0.0}, "{64, 0, 0} (two matches on index 0)");
    }
    {  // Nothing on the first index (it exists, so index 1 has a previous).
        LeagueSchedule s = makeBaseContiguous(4, 3);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 1);
        addMatch(s, 2, 3, 2);
        checkRaw(s, "startToAwayHopCost", {0.0, 0.0, 0.0}, "{0, 0, 0} (index 0 empty)");
    }
    {  // One match on the last index: d(0,1) = 12.
        LeagueSchedule s = makeBaseContiguous(4, 3);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 2);
        checkRaw(s, "awayToEndHopCost", {0.0, 0.0, 12.0}, "{0, 0, 12} (match on the last index)");
    }
    {
        LeagueSchedule s = makeBaseContiguous(4, 3);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        checkRaw(s, "awayToEndHopCost", {0.0, 0.0, 0.0}, "{0, 0, 0} (last index empty)");
    }
    {  // Two derbies on the weekday round 0, one on the weekend round 1.
        LeagueSchedule s = makeBaseContiguous(4, 2);
        s.rounds[1].weekendOrHoliday = true;
        addMatch(s, 0, 1, 0, /*classic*/ true);
        addMatch(s, 2, 3, 0, /*classic*/ true);
        addMatch(s, 1, 0, 1, /*classic*/ true);
        checkRaw(s, "workdayClassicMatchesCost", {2.0, 0.0}, "{2, 0} (two workday derbies)");
    }
    {  // The derby on the weekend, a plain match on the weekday.
        LeagueSchedule s = makeBaseContiguous(4, 2);
        s.rounds[1].weekendOrHoliday = true;
        addMatch(s, 0, 1, 1, /*classic*/ true);
        addMatch(s, 2, 3, 0, /*classic*/ false);
        checkRaw(s, "workdayClassicMatchesCost", {0.0, 0.0}, "{0, 0} (derby on the weekend)");
    }
    {  // Team 0 hosts on 0, visits team 2 on 1: d(0,2) = 13.
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 2, 0, 1);
        checkRaw(s, "homeToAwayHopCost", {13.0}, "{13} (home, then away)");
    }
    {  // Team 0 hosts on both indices.
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 1);
        checkRaw(s, "homeToAwayHopCost", {0.0}, "{0} (home twice)");
    }
    {  // Team 1 visits 0, then 2: d(0,2) = 13.
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 2, 1, 1);
        checkRaw(s, "awayToAwayHopCost", {13.0}, "{13} (away twice)");
    }
    {  // Team 1 visits, then hosts: no away-to-away hop.
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 2, 1);
        checkRaw(s, "awayToAwayHopCost", {0.0}, "{0} (away, then home)");
    }
    {  // Team 1 visits 0, then hosts: the earlier match's d(0,1) = 12.
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 2, 1);
        checkRaw(s, "awayToHomeHopCost", {12.0}, "{12} (away, then home)");
    }
    {  // Team 1 visits twice: no away-to-home hop.
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 2, 1, 1);
        checkRaw(s, "awayToHomeHopCost", {0.0}, "{0} (away twice)");
    }
    std::printf("\n");
}

// The default level and weight of each constraint, and the guards on them.
void verifyCatalog() {
    std::printf("== (h) Catalog and guards ==\n");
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
    rowIs("startToAwayHopCost", Level::Soft, 1.0, false);
    rowIs("awayToEndHopCost", Level::Soft, 1.0, false);
    rowIs("workdayClassicMatchesCost", Level::Soft, 1000.0, false);
    rowIs("teamConflictCost", Level::Hard, 1.0, true);
    rowIs("consecutiveHomeMatchesCost", Level::Hard, 1.0, true);
    rowIs("consecutiveAwayMatchesCost", Level::Hard, 1.0, true);
    rowIs("repeatMatchOnNextDayCost", Level::Hard, 1.0, true);
    rowIs("homeToAwayHopCost", Level::Soft, 1.0, true);
    rowIs("awayToAwayHopCost", Level::Soft, 1.0, true);
    rowIs("awayToHomeHopCost", Level::Soft, 1.0, true);

    check(throwsInvalid([] { defaultConstraints().weight("teamConflictCost", -1); }),
          "a negative weight is refused");
    check(throwsInvalid([] { defaultConstraints().exponent("awayToEndHopCost", 0); }),
          "a zero exponent is refused");

    // On hard, one derby costs its weight, 1000 hard. On soft, a team conflict costs 1 per pair.
    LeagueSchedule s = makeBaseContiguous(4, 2);
    addMatch(s, 0, 1, 0, /*classic*/ true);
    addMatch(s, 0, 2, 0);
    DecomposedCalculator flipped;
    defaultConstraints()
            .hard("workdayClassicMatchesCost")
            .soft("teamConflictCost")
            .only({"workdayClassicMatchesCost", "teamConflictCost"})
            .into(flipped);
    checkScore("derby rule hard, team conflict soft", scoreWith(flipped, s), -1000, -1.0);
    std::printf("\n");
}

// A copy of a default component, for add_instances(): the way the Python bindings build a repeated
// pick.
ConstraintAssembly copyOf(const std::string& name) {
    ConstraintAssembly copy = defaultConstraints();
    copy.only({name});
    return copy;
}

// (0, 1) in round 0 and (2, 0) in round 1. Raw: startToAwayHopCost [d(1, 0) = 21, 0],
// awayToEndHopCost [0, d(2, 0) = 31], homeToAwayHopCost d(0, 2) = 13, everything else 0.
LeagueSchedule repeatInstance() {
    LeagueSchedule s = makeBaseContiguous(4, 2);
    useSyntheticDistances(s);
    addMatch(s, 0, 1, /*round*/ 0);
    addMatch(s, 2, 0, /*round*/ 1);
    ScoreCalculator::prepare(s);
    return s;
}

// The defaults, two of them shifted, plus repeats of per-round and global constraints: literal
// offsets on soft, thresholds, fractional weights, a negative offset and two repeats on the other
// level.
ConstraintAssembly repeatedAssembly() {
    ConstraintAssembly assembly = defaultConstraints();
    assembly.offset("teamConflictCost", 1.0);
    assembly.offset("awayToAwayHopCost", 50.0);
    assembly.add_instances(std::move(copyOf("startToAwayHopCost")
                                             .weight("startToAwayHopCost", 0.5)
                                             .offset("startToAwayHopCost", 40.0)
                                             .clip("startToAwayHopCost", false)));
    assembly.add_instances(std::move(copyOf("homeToAwayHopCost")
                                             .weight("homeToAwayHopCost", 0.25)
                                             .exponent("homeToAwayHopCost", 2.0)
                                             .offset("homeToAwayHopCost", 30.0)));
    assembly.add_instances(std::move(
            copyOf("consecutiveHomeMatchesCost").offset("consecutiveHomeMatchesCost", -1.0)));
    assembly.add_instances(copyOf("repeatMatchOnNextDayCost"));
    assembly.add_instances(std::move(copyOf("workdayClassicMatchesCost")
                                             .offset("workdayClassicMatchesCost", 1.0)
                                             .clip("workdayClassicMatchesCost", false)));
    assembly.add_instances(std::move(copyOf("teamConflictCost")
                                             .soft("teamConflictCost")
                                             .weight("teamConflictCost", 1.5)
                                             .offset("teamConflictCost", 1.0)
                                             .clip("teamConflictCost", false)));
    assembly.add_instances(std::move(copyOf("awayToEndHopCost")
                                             .hard("awayToEndHopCost")
                                             .weight("awayToEndHopCost", 2.0)
                                             .offset("awayToEndHopCost", 25.0)));
    return assembly;
}

void verifyRepeatsAndOffsets() {
    std::printf("== (i) Repeated components, offset / clip ==\n");
    {
        LeagueSchedule s = repeatInstance();
        ConstraintAssembly assembly = copyOf("homeToAwayHopCost");
        assembly.add_instances(std::move(copyOf("homeToAwayHopCost")
                                                 .weight("homeToAwayHopCost", 2.0)
                                                 .exponent("homeToAwayHopCost", 2.0)));
        DecomposedCalculator calculator;
        assembly.into(calculator);
        checkScore("home-to-away km + 2 x km^2 on the total: -(13 + 338)", scoreWith(calculator, s),
                   0, -351.0);
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 2 && entries[0].unit_costs == entries[1].unit_costs &&
                      entries[0].unit_costs.size() == 1 && entries[1].weight == 2.0 &&
                      entries[1].exponent == 2.0 && entries[1].default_weight == 1.0,
              "two global instances, the same total, each with its own knobs");
    }
    {
        LeagueSchedule s = repeatInstance();
        ConstraintAssembly assembly = copyOf("startToAwayHopCost");
        assembly.add_instances(std::move(copyOf("startToAwayHopCost")
                                                 .weight("startToAwayHopCost", 0.5)
                                                 .exponent("startToAwayHopCost", 2.0)));
        DecomposedCalculator calculator;
        assembly.into(calculator);
        checkScore("start hop + 0.5 x start hop^2 per round: -(21 + 220.5)",
                   scoreWith(calculator, s), 0, -241.5);
    }
    {
        // Soft: the default home-to-away 13. Hard: 2 x (13 - 3).
        LeagueSchedule s = repeatInstance();
        ConstraintAssembly assembly = copyOf("homeToAwayHopCost");
        assembly.add_instances(std::move(copyOf("homeToAwayHopCost")
                                                 .hard("homeToAwayHopCost")
                                                 .weight("homeToAwayHopCost", 2.0)
                                                 .offset("homeToAwayHopCost", 3.0)));
        DecomposedCalculator calculator;
        assembly.into(calculator);
        checkScore("soft home-to-away + a hard repeat beyond 3: -20hard", scoreWith(calculator, s),
                   -20, -13.0);
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 2 && entries[0].level == optimaru::Level::Soft &&
                      entries[1].level == optimaru::Level::Hard &&
                      entries[1].default_level == optimaru::Level::Soft,
              "the repeat reports its own level, the default stays soft");
    }
    {
        // Hard: 3 x (21 - 1) on round 0, 0 on round 1.
        LeagueSchedule s = repeatInstance();
        ConstraintAssembly assembly = copyOf("startToAwayHopCost");
        assembly.add_instances(std::move(copyOf("startToAwayHopCost")
                                                 .hard("startToAwayHopCost")
                                                 .weight("startToAwayHopCost", 3.0)
                                                 .offset("startToAwayHopCost", 1.0)));
        DecomposedCalculator calculator;
        assembly.into(calculator);
        checkScore("soft start hop + a hard threshold repeat: -60hard", scoreWith(calculator, s),
                   -60, -21.0);
    }
    {
        LeagueSchedule s = repeatInstance();
        DecomposedCalculator threshold;
        copyOf("startToAwayHopCost").offset("startToAwayHopCost", 10.0).into(threshold);
        checkScore("threshold offset 10: max(0, 21 - 10)", scoreWith(threshold, s), 0, -11.0);
        // Round 1 (raw 0) is rewarded 10.
        DecomposedCalculator literal;
        copyOf("startToAwayHopCost")
                .offset("startToAwayHopCost", 10.0)
                .clip("startToAwayHopCost", false)
                .into(literal);
        checkScore("literal offset 10: (21 - 10) + (0 - 10), every round", scoreWith(literal, s), 0,
                   -1.0);
        DecomposedCalculator negative;
        copyOf("awayToEndHopCost").offset("awayToEndHopCost", -5.0).into(negative);
        checkScore("threshold offset -5 adds to the non-zero round only", scoreWith(negative, s), 0,
                   -36.0);
        DecomposedCalculator negativeLiteral;
        copyOf("awayToEndHopCost")
                .offset("awayToEndHopCost", -5.0)
                .clip("awayToEndHopCost", false)
                .into(negativeLiteral);
        checkScore("literal offset -5 adds to every round: 5 + 36", scoreWith(negativeLiteral, s),
                   0, -41.0);
        // Hard rounds per round: (21 - 0.5) x 3 = 61.5 -> 62. The empty round stays 0.
        DecomposedCalculator hard;
        copyOf("startToAwayHopCost")
                .hard("startToAwayHopCost")
                .weight("startToAwayHopCost", 3.0)
                .offset("startToAwayHopCost", 0.5)
                .into(hard);
        checkScore("hard threshold offset 0.5 at weight 3, rounded per round", scoreWith(hard, s),
                   -62, 0.0);
        // Soft is not rounded: 61.5 + (0 - 0.5) x 3.
        DecomposedCalculator soft;
        copyOf("startToAwayHopCost")
                .weight("startToAwayHopCost", 3.0)
                .offset("startToAwayHopCost", 0.5)
                .clip("startToAwayHopCost", false)
                .into(soft);
        checkScore("soft literal offset 0.5 at weight 3: -(61.5 - 1.5)", scoreWith(soft, s), 0,
                   -60.0);
        DecomposedCalculator globalThreshold;
        copyOf("homeToAwayHopCost").offset("homeToAwayHopCost", 3.0).into(globalThreshold);
        checkScore("home-to-away threshold offset 3: 13 - 3", scoreWith(globalThreshold, s), 0,
                   -10.0);
        DecomposedCalculator globalLiteral;
        copyOf("homeToAwayHopCost")
                .offset("homeToAwayHopCost", 20.0)
                .clip("homeToAwayHopCost", false)
                .into(globalLiteral);
        checkScore("home-to-away literal offset 20: 13 - 20, a reward", scoreWith(globalLiteral, s),
                   0, 7.0);
        // On soft a total of 0 is rewarded. On hard the reset refuses this pick.
        DecomposedCalculator zeroSoft;
        copyOf("teamConflictCost")
                .soft("teamConflictCost")
                .offset("teamConflictCost", 1.0)
                .clip("teamConflictCost", false)
                .into(zeroSoft);
        checkScore("soft team conflict literal offset 1 on a 0 total: +1soft",
                   scoreWith(zeroSoft, s), 0, 1.0);
    }
    {
        // On hard the literal formula with an offset is refused at reset, for either sign and any
        // setter order: +1 would reward a schedule without team conflicts and hide another
        // violation, -1 would charge one without a violation.
        auto refusal = [](const std::string& name) {
            return "Constraint '" + name +
                   "' cannot use clip=false with a non-zero offset on a level "
                   "that counts toward the hard score (hard 0 must mean no "
                   "violation)";
        };
        auto resetRefusal = [](ConstraintAssembly assembly) {
            LeagueSchedule s = repeatInstance();
            DecomposedCalculator calculator;
            assembly.into(calculator);
            try {
                scoreWith(calculator, s);
            } catch (const std::logic_error& error) {
                return std::string(error.what());
            }
            return std::string();
        };
        check(resetRefusal(copyOf("teamConflictCost")
                                   .offset("teamConflictCost", 1.0)
                                   .clip("teamConflictCost", false)) ==
                              refusal("teamConflictCost") &&
                      resetRefusal(copyOf("teamConflictCost")
                                           .clip("teamConflictCost", false)
                                           .offset("teamConflictCost", -1.0)) ==
                              refusal("teamConflictCost"),
              "team conflict literal offset +-1 on hard: refused at reset");
        check(resetRefusal(copyOf("consecutiveAwayMatchesCost")
                                   .offset("consecutiveAwayMatchesCost", 2.0)
                                   .clip("consecutiveAwayMatchesCost", false)) ==
                      refusal("consecutiveAwayMatchesCost"),
              "consecutive away literal offset on hard: refused at reset");
        check(resetRefusal(copyOf("startToAwayHopCost")
                                   .offset("startToAwayHopCost", 10.0)
                                   .clip("startToAwayHopCost", false)
                                   .hard("startToAwayHopCost")) == refusal("startToAwayHopCost"),
              "start hop literal offset moved to hard afterwards: refused at "
              "reset");
        ConstraintAssembly repeated = copyOf("teamConflictCost");
        repeated.add_instances(std::move(copyOf("teamConflictCost")
                                                 .offset("teamConflictCost", 1.0)
                                                 .clip("teamConflictCost", false)));
        check(resetRefusal(std::move(repeated)) == refusal("teamConflictCost"),
              "a hard literal repeat next to the default: refused at reset");
        check(resetRefusal(copyOf("teamConflictCost").offset("teamConflictCost", 1.0)).empty() &&
                      resetRefusal(copyOf("teamConflictCost").clip("teamConflictCost", false))
                              .empty() &&
                      resetRefusal(copyOf("teamConflictCost")
                                           .offset("teamConflictCost", 1.0)
                                           .clip("teamConflictCost", false)
                                           .soft("teamConflictCost"))
                              .empty(),
              "team conflict: a threshold offset or clip=false with offset 0 "
              "on hard, and the literal offset on soft, are allowed");
    }
    {
        // Random walk: incremental == a fresh calculator of the same assembly.
        LeagueSchedule s = buildRandomInstance(/*matches*/ 30, /*seed*/ 7);
        ScoreCalculator::prepare(s);
        DecomposedCalculator calculator;
        repeatedAssembly().into(calculator);
        optimaru::Editor<LeagueSchedule> editor(s, calculator);
        std::mt19937_64 rng(321);
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        const int matchCount = s.matchCount();
        const int value_count = s.roundCount();
        int mismatches = 0;
        double drift = 0.0;
        const int steps = 3000;
        for (int step = 0; step < steps; ++step) {
            if (unit(rng) < 0.75) {
                const int match = static_cast<int>(rng() % matchCount);
                const int value = unit(rng) < 0.10 ? -1 : static_cast<int>(rng() % value_count);
                editor.assign(match, value);
            } else {
                const int a = static_cast<int>(rng() % matchCount);
                const int b = static_cast<int>(rng() % matchCount);
                const int va = s.matches[a].round;
                const int vb = s.matches[b].round;
                editor.assign(a, vb);
                editor.assign(b, va);
            }
            LeagueSchedule shadow = s;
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
        LeagueSchedule s = buildRandomInstance(/*matches*/ 20, /*seed*/ 11);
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
    verifyOverrides();
    verifyConstraintTotals();
    verifyFullAssertSolve();
    verifyAssemblyBuilder();
    verifyRawCostsByHand();
    verifyCatalog();
    verifyRepeatsAndOffsets();

    if (failures == 0) {
        std::printf("All sports-league-scheduling plugin checks PASSED.\n");
        return 0;
    }
    std::printf("%d sports-league-scheduling plugin check(s) FAILED.\n", failures);
    return 1;
}
