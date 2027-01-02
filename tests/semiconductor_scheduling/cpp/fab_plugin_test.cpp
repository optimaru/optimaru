// Tests of the constraint components and the assembly (fab/constraints.hpp).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "fab/constraints.hpp"
#include "fab/score/calculation/score_calculator.hpp"
#include "fab/solver.hpp"
#include "fab_fixtures.hpp"
#include "optimaru/solution/editor.hpp"

using namespace fab;
using namespace fabtest;

namespace {

Score scoreWith(DecomposedCalculator& calculator, SemiconductorSchedule& schedule) {
    calculator.rebuild(schedule);
    return calculator.score();
}

// Exact: the hand cases below are exact in binary.
bool sameScore(const Score& a, const Score& b) { return a.hard == b.hard && a.soft == b.soft; }

// The raw cost per constraint name.
std::map<std::string, double> rawByName(SemiconductorSchedule& schedule) {
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(schedule);
    calculator.score();
    std::map<std::string, double> out;
    for (const auto& entry : calculator.constraint_costs())
        out[entry.name] = entry.unit_costs.size() == 1 ? entry.unit_costs[0] : -1.0;
    return out;
}

void verifyComponentsAlone() {
    int mismatches = 0;
    for (int round = 0; round < 40; ++round) {
        SemiconductorSchedule s = randomInstance(static_cast<std::uint64_t>(round) + 500);
        const RawTotals raw = ScoreCalculator::rawCosts(s);
        CatalogConstraints::for_each([&](auto tag) {
            using Component = typename decltype(tag)::type;
            DecomposedCalculator calculator;
            calculator.emplace<Component>();
            const double cost = Component::kDefaultWeight * raw[termOf<Component>()];
            const Score expected = Component::kDefaultLevel == optimaru::Level::Hard
                                           ? Score{-std::llround(cost), 0.0}
                                           : Score{0, -cost};
            if (!(scoreWith(calculator, s) == expected)) ++mismatches;
        });
    }
    check(mismatches == 0, "(a) each component alone scores exactly its term");
}

// _fab_problem of tests/semiconductor_scheduling/test_solve.py, with its assignments.
SemiconductorSchedule fabProblem() {
    Builder b;
    b.machine("M1", "PHOTO", 1, 1, {{3, 5}}).machine("M2", "PHOTO").machine("F1", "DIFF", 2, 2);
    b.setup("PHOTO", "X", "Y", 3).transport("PHOTO", "DIFF", 3);
    b.lot("L1", 2, 12, 2).op("PHOTO", "X", {{"M1", 4, 1}}, {}, 0, 3).op("DIFF", "X", {{"F1", 5}});
    b.lot("L2", 0, 30).op("PHOTO", "Y", {{"M1", 4}}).op("DIFF", "Y", {{"F1", 5}});
    b.lot("L3", 0, 30).op("DIFF", "X", {{"F1", 5}});
    b.assign("L1", "PHOTO", "M1", 0, 4).assign("L1", "DIFF", "F1", 10, 15);
    b.assign("L2", "PHOTO", "M1", 2, 6).assign("L2", "DIFF", "F1", 11, 16);
    b.assign("L3", "DIFF", "F1", 12, 17);
    return b.build();
}

void verifyOverrides() {
    SemiconductorSchedule s = fabProblem();
    // Hard 26, soft 135 at the defaults (fab_test).
    {
        DecomposedCalculator calculator;
        defaultConstraints().soft("machineCapacityCost").into(calculator);
        const Score score = scoreWith(calculator, s);
        check(score.hard == -24 && score.soft == -137.0,
              "(b) machineCapacityCost demoted: 2 moves to soft");
    }
    {
        DecomposedCalculator calculator;
        defaultConstraints()
                .weight("weightedTardinessCost", 4)
                .hard("makespanCost")
                .into(calculator);
        const Score score = scoreWith(calculator, s);
        check(score.hard == -(26 + 17) && score.soft == -(1.0 + 3 + 8 + 4 * 6 + 46),
              "(b) tardiness weight 4, makespan made hard");
    }
    {
        DecomposedCalculator calculator;
        defaultConstraints()
                .exponent("batchFamilyConflictCost", 2.0)
                .exponent("cycleTimeCost", 0.5)
                .into(calculator);
        const Score score = scoreWith(calculator, s);
        check(score.hard == -(26 - 8 + 64),
              "(b) exponent 2 shapes the family conflict TOTAL: 8 -> 64");
        check(std::fabs(score.soft - (-(1.0 + 3 + 8 + 60 + std::sqrt(46.0) + 17))) < 1e-9,
              "(b) exponent 0.5 shapes the cycle-time total");
    }
    {
        DecomposedCalculator calculator;
        defaultConstraints().weight("maxQueueTimeCost", 0.5).into(calculator);
        // 0.5 * 3 = 1.5 rounds half away from zero to 2, per constraint.
        check(scoreWith(calculator, s).hard == -(26 - 3 + 2),
              "(b) fractional hard weight rounds per constraint");
    }
}

void verifyTotals() {
    SemiconductorSchedule s = fabProblem();
    DecomposedCalculator calculator;
    defaultConstraints().weight("makespanCost", 3).soft("lotRoutePrecedenceCost").into(calculator);
    const Score score = scoreWith(calculator, s);
    double hard = 0;
    double soft = 0;
    for (const auto& total : calculator.constraint_totals())
        (total.is_hard ? hard : soft) += total.cost;
    check(score.hard == -static_cast<std::int64_t>(hard) && score.soft == -soft,
          "(c) constraintTotals() sum to the score");
}

void verifySolveFullAssert() {
    bool ok = true;
    try {
        for (int seed = 0; seed < 4; ++seed) {
            SemiconductorSchedule s = randomInstance(900 + static_cast<std::uint64_t>(seed));
            s.warmStart = seed % 2 == 1;
            DecomposedCalculator calculator;
            defaultConstraints().weight("weightedTardinessCost", 2).into(calculator);
            Solver::Config config;
            config.score_checks = optimaru::ScoreChecks::Full;
            config.step_limit = 300;
            config.seed = static_cast<std::uint64_t>(seed);
            Solver(config).solve(s, calculator);
            DecomposedCalculator again;
            defaultConstraints().weight("weightedTardinessCost", 2).into(again);
            ok &= scoreWith(again, s) == s.score && !s.searching;
        }
    } catch (const std::exception& error) {
        std::printf("  %s\n", error.what());
        ok = false;
    }
    check(ok, "(d) solve(schedule, calculator) under FULL_ASSERT; the score is the assembly's");
}

void verifyRawCostsByHand() {
    SemiconductorSchedule s = fabProblem();
    auto raw = rawByName(s);
    const std::map<std::string, double> expected{
            {"machineEligibilityCost", 0},
            {"lotRoutePrecedenceCost", 2},
            {"machineCapacityCost", 2},
            {"batchCapacityCost", 3},
            {"batchFamilyConflictCost", 8},
            {"missingSetupTimeCost", 5},
            {"machineUnavailabilityCost", 3},
            {"maxQueueTimeCost", 3},
            {"minQueueTimeCost", 0},
            {"missingTransportTimeCost", 0},
            {"auxiliaryResourceCapacityCost", 0},
            {"auxiliaryResourceUnavailabilityCost", 0},
            {"pinnedAssignmentsCost", 0},
            {"maxCycleTimeCost", 0},
            {"machinePreferenceCost", 1},
            {"minBatchSizeCost", 3},
            {"machineLoadImbalanceCost", 8},
            {"weightedTardinessCost", 6},
            {"cycleTimeCost", 46},
            {"makespanCost", 17},
    };
    for (const auto& [name, cost] : expected)
        check(raw.at(name) == cost, "(e) fab fixture by hand: " + name);

    Builder r;
    r.machine("M1", "G1").machine("M2", "G2").resource("RETICLE", 1, {{3, 5}});
    r.lot("L1", 0, 20, 1, 6).op("O1", "F", {{"M1", 4}}, {"RETICLE"}, 4).op("O2", "F", {{"M2", 2}});
    r.lot("L2", 0, 20).op("O1", "F", {{"M1", 4}}, {"RETICLE"});
    r.pin("L1", "O1", "M1", 1, 5);
    r.assign("L1", "O1", "M1", 0, 4).assign("L1", "O2", "M2", 6, 8).assign("L2", "O1", "M1", 2, 6);
    SemiconductorSchedule rs = r.build();
    raw = rawByName(rs);
    check(raw["minQueueTimeCost"] == 2 && raw["auxiliaryResourceCapacityCost"] == 2 &&
                  raw["auxiliaryResourceUnavailabilityCost"] == 3 &&
                  raw["pinnedAssignmentsCost"] == 1 && raw["maxCycleTimeCost"] == 2 &&
                  raw["machineEligibilityCost"] == 0,
          "(e) resource fixture: min queue 2, resource 2 and 3, pin 1, max cycle 2");

    // A feasible schedule: only cycle time and makespan are not 0.
    Builder z;
    z.machine("M1", "G1", 1, 1, {{20, 25}}).machine("M2", "G1").machine("F1", "G2", 2, 2);
    z.resource("R", 1, {{30, 35}});
    z.setup("G1", "A", "B", 2).transport("G1", "G2", 1);
    z.lot("L1", 0, 50, 1, 40).op("O1", "A", {{"M1", 4}}, {"R"}, 1, 10).op("O2", "X", {{"F1", 5}});
    z.lot("L2", 0, 50).op("O1", "B", {{"M1", 3}}).op("O2", "X", {{"F1", 5}});
    z.lot("L3", 0, 50).op("O1", "B", {{"M2", 7}});
    z.pin("L1", "O1", "M1", 0, 4);
    z.assign("L1", "O1", "M1", 0, 4).assign("L2", "O1", "M1", 6, 9);
    z.assign("L1", "O2", "F1", 10, 15, "B1").assign("L2", "O2", "F1", 10, 15, "B1");
    z.assign("L3", "O1", "M2", 0, 7);
    SemiconductorSchedule zs = z.build();
    raw = rawByName(zs);
    bool zero = true;
    for (const auto& [name, cost] : expected) {
        if (name != "cycleTimeCost" && name != "makespanCost") zero &= raw.at(name) == 0.0;
    }
    check(zero && raw["cycleTimeCost"] == 37 && raw["makespanCost"] == 15,
          "(e) feasible fixture: cycle 37, makespan 15, the others 0");
    zs.assignments.clear();
    raw = rawByName(zs);
    check(raw["cycleTimeCost"] == 0 && raw["makespanCost"] == 0 &&
                  raw["weightedTardinessCost"] == 0,
          "(e) nothing completed: cycle time, makespan, tardiness 0");
}

void verifyCatalog() {
    using L = optimaru::Level;
    const auto rows = defaultConstraints().info();
    auto rowIs = [&rows](const char* name, L level, double weight) {
        const auto row = std::find_if(rows.begin(), rows.end(),
                                      [&](const auto& r) { return r.name == name; });
        check(row != rows.end() && row->default_level == level && row->default_weight == weight &&
                      row->level_flippable && !row->reward && row->is_global &&
                      row->default_enabled,
              std::string("(f) info(): ") + name);
    };
    for (const char* name :
         {"machineEligibilityCost", "lotRoutePrecedenceCost", "machineCapacityCost",
          "batchCapacityCost", "batchFamilyConflictCost", "missingSetupTimeCost",
          "machineUnavailabilityCost", "maxQueueTimeCost", "minQueueTimeCost",
          "missingTransportTimeCost", "auxiliaryResourceCapacityCost",
          "auxiliaryResourceUnavailabilityCost", "pinnedAssignmentsCost", "maxCycleTimeCost"})
        rowIs(name, L::Hard, 1.0);
    for (const char* name : {"machinePreferenceCost", "minBatchSizeCost",
                             "machineLoadImbalanceCost", "cycleTimeCost", "makespanCost"})
        rowIs(name, L::Soft, 1.0);
    rowIs("weightedTardinessCost", L::Soft, 10.0);
    // Every constraint can change its level.
    bool flips = true;
    try {
        defaultConstraints().soft("pinnedAssignmentsCost").hard("makespanCost");
    } catch (const std::invalid_argument&) {
        flips = false;
    }
    check(flips, "(f) hard constraints demote, soft ones promote");
}

// A fresh copy of one default component, to append with add_instances(), as the Python bindings do
// for a pick list. Every component is global: the offset shapes the copy's total. The copies share
// the calculator's one ScheduleView.
ConstraintAssembly copyOf(const std::string& name) {
    ConstraintAssembly copy = defaultConstraints();
    copy.only({name});
    return copy;
}

Score scoreOf(ConstraintAssembly assembly, SemiconductorSchedule s) {
    DecomposedCalculator calculator;
    std::move(assembly).into(calculator);
    return scoreWith(calculator, s);
}

// The defaults with hard and soft totals repeated or shifted, a fractional hard weight on a
// threshold, and a soft one made hard and back. Literal copies of the hard constraints are soft:
// hard refuses the literal formula with an offset.
ConstraintAssembly repeatedAssembly() {
    ConstraintAssembly assembly = defaultConstraints();
    assembly.offset("makespanCost", 5.0).clip("makespanCost", false);
    assembly.offset("machineCapacityCost", 1.0);
    assembly.add_instances(std::move(copyOf("makespanCost")
                                             .weight("makespanCost", 0.5)
                                             .exponent("makespanCost", 2.0)
                                             .offset("makespanCost", 10.0)));
    assembly.add_instances(std::move(copyOf("lotRoutePrecedenceCost")
                                             .weight("lotRoutePrecedenceCost", 1.5)
                                             .offset("lotRoutePrecedenceCost", 0.5)));
    assembly.add_instances(std::move(copyOf("lotRoutePrecedenceCost")
                                             .soft("lotRoutePrecedenceCost")
                                             .weight("lotRoutePrecedenceCost", 1.5)
                                             .offset("lotRoutePrecedenceCost", 0.5)
                                             .clip("lotRoutePrecedenceCost", false)));
    assembly.add_instances(
            std::move(copyOf("batchFamilyConflictCost").offset("batchFamilyConflictCost", -2.0)));
    assembly.add_instances(
            std::move(copyOf("pinnedAssignmentsCost").offset("pinnedAssignmentsCost", -1.0)));
    assembly.add_instances(std::move(copyOf("pinnedAssignmentsCost")
                                             .soft("pinnedAssignmentsCost")
                                             .offset("pinnedAssignmentsCost", -1.0)
                                             .clip("pinnedAssignmentsCost", false)));
    assembly.add_instances(std::move(copyOf("weightedTardinessCost")
                                             .weight("weightedTardinessCost", 0.25)
                                             .exponent("weightedTardinessCost", 1.5)
                                             .offset("weightedTardinessCost", 20.0)
                                             .clip("weightedTardinessCost", false)));
    assembly.add_instances(
            std::move(copyOf("cycleTimeCost").hard("cycleTimeCost").offset("cycleTimeCost", 30.0)));
    assembly.add_instances(std::move(copyOf("machineCapacityCost").soft("machineCapacityCost")));
    return assembly;
}

void verifyRepeatsAndOffsets() {
    // fabProblem(): makespan 17, cycle time 46, machine capacity 2, family conflict 8, max queue
    // time 3, pinnedAssignmentsCost 0.
    const SemiconductorSchedule s = fabProblem();
    {
        ConstraintAssembly assembly = copyOf("makespanCost");
        assembly.add_instances(std::move(
                copyOf("makespanCost").weight("makespanCost", 0.5).exponent("makespanCost", 2.0)));
        DecomposedCalculator calculator;
        assembly.into(calculator);
        SemiconductorSchedule copy = s;
        const Score score = scoreWith(calculator, copy);
        check(score.hard == 0 && score.soft == -(17 + 0.5 * 289),
              "(g) makespan + 0.5 x makespan^2: -161.5 soft");
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 2 && entries[0].unit_costs == entries[1].unit_costs &&
                      entries[0].unit_costs == std::vector<double>{17.0} &&
                      entries[1].weight == 0.5 && entries[1].exponent == 2.0 &&
                      entries[1].default_weight == 1.0 && entries[0].name == entries[1].name,
              "(g) two instances, the same raw total, each with its own knobs");
        ConstraintAssembly twice = copyOf("machineCapacityCost");
        twice.add_instances(copyOf("machineCapacityCost"));
        check(scoreOf(std::move(twice), s).hard == -4, "(g) identical picks count twice: 2 x 2");
    }
    {
        // Each copy on its own level: makespan 17 on soft, 2 x (17 - 15) on hard.
        ConstraintAssembly assembly = copyOf("makespanCost");
        assembly.add_instances(std::move(copyOf("makespanCost")
                                                 .hard("makespanCost")
                                                 .weight("makespanCost", 2.0)
                                                 .offset("makespanCost", 15.0)));
        DecomposedCalculator calculator;
        assembly.into(calculator);
        SemiconductorSchedule copy = s;
        const Score score = scoreWith(calculator, copy);
        check(score.hard == -4 && score.soft == -17.0,
              "(g) soft makespan + a hard repeat beyond 15: -4 hard / -17 soft");
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 2 && entries[0].level == optimaru::Level::Soft &&
                      entries[1].level == optimaru::Level::Hard &&
                      entries[1].default_level == optimaru::Level::Soft,
              "(g) the repeat reports its own level, the default stays soft");
    }
    check(scoreOf(copyOf("makespanCost").offset("makespanCost", 10.0), s).soft == -7.0,
          "(g) threshold offset 10 on the makespan 17: -7");
    check(scoreOf(copyOf("makespanCost").offset("makespanCost", 20.0).clip("makespanCost", false),
                  s)
                          .soft == 3.0,
          "(g) literal offset 20 on 17: 17 - 20 = -3, +3 soft");
    // On soft: hard refuses the literal formula with an offset.
    check(sameScore(scoreOf(copyOf("pinnedAssignmentsCost")
                                    .soft("pinnedAssignmentsCost")
                                    .offset("pinnedAssignmentsCost", 2.0)
                                    .clip("pinnedAssignmentsCost", false),
                            s),
                    Score{0, 2.0}),
          "(g) soft literal offset 2 on a raw 0 (no pins): charged, +2");
    check(scoreOf(copyOf("pinnedAssignmentsCost").offset("pinnedAssignmentsCost", -1.0), s).hard ==
                  0,
          "(g) a negative threshold offset leaves a raw 0 at 0");
    check(sameScore(scoreOf(copyOf("pinnedAssignmentsCost")
                                    .soft("pinnedAssignmentsCost")
                                    .offset("pinnedAssignmentsCost", -1.0)
                                    .clip("pinnedAssignmentsCost", false),
                            s),
                    Score{0, -1.0}),
          "(g) a negative soft literal offset charges a raw 0: 0 + 1");
    check(scoreOf(copyOf("batchFamilyConflictCost").offset("batchFamilyConflictCost", -2.0), s)
                          .hard == -10,
          "(g) a negative threshold offset adds to a non-zero total: 8 + 2");
    check(sameScore(scoreOf(copyOf("maxQueueTimeCost").offset("maxQueueTimeCost", 0.5), s),
                    Score{-3, 0.0}),
          "(g) a hard threshold offset rounds the total: 3 - 0.5 = 2.5 -> 3");
    check(sameScore(scoreOf(copyOf("maxQueueTimeCost")
                                    .soft("maxQueueTimeCost")
                                    .offset("maxQueueTimeCost", 0.5)
                                    .clip("maxQueueTimeCost", false),
                            s),
                    Score{0, -2.5}),
          "(g) a soft literal offset is not rounded: 3 - 0.5 = 2.5");
    check(sameScore(scoreOf(copyOf("pinnedAssignmentsCost")
                                    .soft("pinnedAssignmentsCost")
                                    .weight("pinnedAssignmentsCost", 3.0)
                                    .offset("pinnedAssignmentsCost", 0.5)
                                    .clip("pinnedAssignmentsCost", false),
                            s),
                    Score{0, 1.5}),
          "(g) soft: 3 x (0 - 0.5) = -1.5, +1.5");
    {
        DecomposedCalculator calculator;
        copyOf("cycleTimeCost")
                .offset("cycleTimeCost", 2.5)
                .clip("cycleTimeCost", false)
                .into(calculator);
        SemiconductorSchedule copy = s;
        scoreWith(calculator, copy);
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 1 && entries[0].offset == 2.5 && !entries[0].clip &&
                      !entries[0].scoped && entries[0].unit_costs == std::vector<double>{46.0},
              "(g) constraintCosts() reports the offset and clip, the raw total unshaped");
    }
    {
        // On hard the literal formula with an offset is refused at reset, for either sign and any
        // setter order: +2 would score the machine capacity total of 2 as 0, -1 would charge a
        // total without a violation.
        auto refusal = [](const std::string& name) {
            return "Constraint '" + name +
                   "' cannot use clip=false with a non-zero offset on a level that counts "
                   "toward the hard score (hard 0 must mean no violation)";
        };
        auto resetRefusal = [&s](ConstraintAssembly assembly) {
            try {
                scoreOf(std::move(assembly), s);
            } catch (const std::logic_error& error) {
                return std::string(error.what());
            }
            return std::string();
        };
        check(resetRefusal(copyOf("machineCapacityCost")
                                   .offset("machineCapacityCost", 2.0)
                                   .clip("machineCapacityCost", false)) ==
                              refusal("machineCapacityCost") &&
                      resetRefusal(copyOf("machineCapacityCost")
                                           .clip("machineCapacityCost", false)
                                           .offset("machineCapacityCost", -1.0)) ==
                              refusal("machineCapacityCost"),
              "(g) machine capacity literal offset +2 / -1 on its default hard: refused at reset");
        check(resetRefusal(copyOf("makespanCost")
                                   .offset("makespanCost", 20.0)
                                   .clip("makespanCost", false)
                                   .hard("makespanCost")) == refusal("makespanCost"),
              "(g) makespan literal offset moved to hard afterwards: refused at reset");
        ConstraintAssembly repeated = copyOf("lotRoutePrecedenceCost");
        repeated.add_instances(std::move(copyOf("lotRoutePrecedenceCost")
                                                 .offset("lotRoutePrecedenceCost", 1.0)
                                                 .clip("lotRoutePrecedenceCost", false)));
        check(resetRefusal(std::move(repeated)) == refusal("lotRoutePrecedenceCost"),
              "(g) a hard literal repeat next to the default: refused at reset");
        check(resetRefusal(copyOf("machineCapacityCost").offset("machineCapacityCost", 2.0))
                              .empty() &&
                      resetRefusal(copyOf("machineCapacityCost").clip("machineCapacityCost", false))
                              .empty() &&
                      resetRefusal(copyOf("machineCapacityCost")
                                           .offset("machineCapacityCost", 2.0)
                                           .clip("machineCapacityCost", false)
                                           .soft("machineCapacityCost"))
                              .empty(),
              "(g) machine capacity: a threshold offset or clip=false with offset 0 on hard, and "
              "the "
              "literal offset on soft, are allowed");
    }
    {
        int mismatches = 0;
        int moves = 0;
        for (int instance = 0; instance < 30; ++instance) {
            SemiconductorSchedule w =
                    randomInstance(static_cast<std::uint64_t>(instance) * 37 + 11);
            w.warmStart = instance % 2 == 0;
            beginSearch(w);
            DecomposedCalculator calculator;
            repeatedAssembly().into(calculator);
            optimaru::Editor<SemiconductorSchedule> editor(w, calculator);
            std::mt19937_64 rng(static_cast<std::uint64_t>(instance) + 77);
            const int n = w.rowCount();
            for (int m = 0; m < 200; ++m, ++moves) {
                const int row = static_cast<int>(rng() % static_cast<std::uint64_t>(n));
                const int old = w.rows[static_cast<std::size_t>(row)].value;
                if (m % 4 == 3 && n > 1) {
                    const int other = static_cast<int>(rng() % static_cast<std::uint64_t>(n));
                    editor.begin_batch();
                    editor.assign(row, randomValue(w, rng, false));
                    editor.assign(other, randomValue(w, rng, true));
                    editor.end_batch();
                } else {
                    editor.assign(row, randomValue(w, rng, true));
                    if (m % 5 == 0) {
                        editor.score();
                        editor.assign(row, old);  // a rejected move
                    }
                }
                const Score incremental = editor.score();
                SemiconductorSchedule copy = w;
                DecomposedCalculator fresh;
                repeatedAssembly().into(fresh);
                const Score full = scoreWith(fresh, copy);
                if (!optimaru::scores_agree(incremental, full) && ++mismatches <= 3) {
                    std::printf("  MISMATCH instance %d move %d: incremental=%s full=%s\n",
                                instance, m, incremental.str().c_str(), full.str().c_str());
                }
            }
        }
        check(mismatches == 0,
              "(g) " + std::to_string(moves) +
                      " moves with repeated, shifted components: incremental == fresh");
    }
    bool ok = true;
    try {
        for (int seed = 0; seed < 4; ++seed) {
            SemiconductorSchedule w = randomInstance(950 + static_cast<std::uint64_t>(seed));
            w.warmStart = seed % 2 == 1;
            DecomposedCalculator calculator;
            repeatedAssembly().into(calculator);
            Solver::Config config;
            config.score_checks = optimaru::ScoreChecks::Full;
            config.step_limit = 300;
            config.seed = static_cast<std::uint64_t>(seed);
            Solver(config).solve(w, calculator);
            DecomposedCalculator again;
            repeatedAssembly().into(again);
            ok &= optimaru::scores_agree(w.score, scoreWith(again, w)) && !w.searching;
        }
    } catch (const std::exception& error) {
        std::printf("  %s\n", error.what());
        ok = false;
    }
    check(ok,
          "(g) FULL_ASSERT solves with repeated, shifted components; the score is the assembly's");
}

}  // namespace

int main() {
    verifyComponentsAlone();
    verifyOverrides();
    verifyTotals();
    verifySolveFullAssert();
    verifyRawCostsByHand();
    verifyCatalog();
    verifyRepeatsAndOffsets();
    return finish("fab_plugin_test");
}
