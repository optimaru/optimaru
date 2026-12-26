// Plugin-assembly (bp/constraints.hpp) tests, engine test/ style: check() + a
// non-zero exit on any failure.
//   (a) the default assembly on the engine's DecomposedObjective
//       reproduces the full recompute bit for bit on 500 random
//       assignments (unassigned items, colours, duplicated conflicts), and
//       each constraint's unit costs sum to the full recompute's raw total
//   (b) incremental == full recompute across 5000 random moves driven
//       through the engine's Editor protocol (plugin path), for the
//       default assembly and for one with exponents != 1 on the delta-path
//       components and fractional hard weights: after every move the score
//       and every unit cost equal a fresh assembly's, and every constraint
//       is non-zero during the walk
//   (c) partial assemblies: removing one component removes exactly that term
//   (d) weight / level / exponent overrides against hand calculation,
//       including the documented per-bin exponent granularity
//   (e) constraint_totals() explains exactly the reported score
//   (f) solve(problem, calculator) under ScoreChecks::Full, every component shaped
//       or re-weighted
//   (g) the defaultConstraints() builder: named edits == by-hand assembly
//   (h) each component's raw cost, hand-calculated: a positive and a zero
//       case per constraint (raw 0 = no violation), and the costs shapes
//       (n entries per unit constraint, one for usedBinsCost)
//   (i) the catalog: info() off the default assembly == the components'
//       kDefaultWeight / kDefaultLevel; the knob guards
//   (j) the macro moves (bp/move/custom/moves.hpp) on the plugin path: EmptyBinMove,
//       RepackMove and TradeMove driven through the engine's move protocol (apply, score,
//       keep or roll back) on the default and the shaped assembly; after
//       every apply and every undo the score and every unit cost equal a
//       fresh assembly's
//   (k) repeated components and the offset / clip knobs: hand-calculated
//       repeats of a per-bin and the global rule, threshold and literal
//       offsets by hand (literal mode charges every bin 0..n-1, an empty one
//       included; the global shapes its one count), the literal formula
//       refused on hard at reset and kept on soft, incremental == a fresh
//       recompute over random variable and macro moves, and a ScoreChecks::Full
//       solve with repeated, shifted components
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "bp/constraints.hpp"
#include "bp/model/domain.hpp"
#include "bp/move/custom/moves.hpp"
#include "bp/score/calculation/score_calculator.hpp"
#include "bp/solver.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/testing/check.hpp"

#include "bp_fixtures.hpp"

using namespace bp;
using namespace bp_fixtures;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

bool sameScore(const Score& a, const Score& b) {
    return a.hard == b.hard && std::fabs(a.soft - b.soft) < 1e-9;
}

Item makeItem(const std::string& id, std::int64_t weight, int bin = -1,
              const char* color = nullptr) {
    Item item;
    item.id = id;
    item.weight = weight;
    item.bin = bin;
    if (color != nullptr) item.color = std::string(color);
    return item;
}

BinPackingProblem randomInstance(int n, std::uint64_t seed, int colors, int conflicts) {
    std::mt19937_64 rng(seed);
    BinPackingProblem p;
    p.binCapacity = 20;
    for (int i = 0; i < n; ++i) {
        Item item = makeItem("i" + std::to_string(i), 1 + static_cast<std::int64_t>(rng() % 12));
        if (colors > 0 && rng() % 3 != 0) item.color = "c" + std::to_string(rng() % colors);
        p.items.push_back(item);
    }
    for (int k = 0; k < conflicts; ++k) {
        const int a = static_cast<int>(rng() % n);
        int b = static_cast<int>(rng() % (n - 1));
        if (b >= a) ++b;
        p.conflicts.emplace_back("i" + std::to_string(a), "i" + std::to_string(b));
        if (k % 4 == 0) p.conflicts.emplace_back("i" + std::to_string(b), "i" + std::to_string(a));
    }
    return p;
}

void randomize(BinPackingProblem& p, std::mt19937_64& rng, int bins, double unassigned) {
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    for (Item& item : p.items)
        item.bin = unit(rng) < unassigned ? -1 : static_cast<int>(rng() % bins);
}

Score scoreWith(DecomposedCalculator& calculator, BinPackingProblem& p) {
    ScoreCalculator::prepare(p);
    calculator.rebuild(p);
    return calculator.score();
}

// The raw unit costs of every component, in assembly (catalog) order.
std::vector<std::vector<double>> unit_costs(const DecomposedCalculator& calculator) {
    std::vector<std::vector<double>> costs;
    for (const auto& entry : calculator.constraint_costs()) costs.push_back(entry.unit_costs);
    return costs;
}

// The defaults, or the defaults shaped so that the two delta-path components
// (colour, conflicts) run at exponent != 1 and two hard weights are
// fractional (rounded per bin).
void assemble(DecomposedCalculator& calculator, bool shaped) {
    if (!shaped) {
        addDefaultConstraints(calculator);
        return;
    }
    defaultConstraints()
            .weight("binCapacityCost", 0.5)
            .weight("colorConflictCost", 1.5)
            .exponent("colorConflictCost", 2.0)
            .exponent("itemConflictCost", 3.0)
            .into(calculator);
}

// -------------------------------------------------------------------------
// (a) default assembly == full recompute
// -------------------------------------------------------------------------
void verifyAssemblyParity() {
    std::printf("== (a) default assembly == full recompute ==\n");
    BinPackingProblem p = randomInstance(24, 3, 4, 20);
    std::mt19937_64 rng(9);
    int mismatches = 0;
    int costMismatches = 0;
    for (int trial = 0; trial < 500; ++trial) {
        randomize(p, rng, 1 + static_cast<int>(rng() % 8), trial % 5 == 0 ? 0.2 : 0.0);
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        const Score plugin = scoreWith(calculator, p);
        const Score full = ScoreCalculator::score(p);
        if ((plugin.hard != full.hard || plugin.soft != full.soft) && ++mismatches <= 3) {
            std::printf("  MISMATCH trial %d: plugin=%s full=%s\n", trial, plugin.str().c_str(),
                        full.str().c_str());
        }
        if (rawTotals(calculator) != asList(ScoreCalculator::rawCosts(p)) && ++costMismatches <= 3)
            std::printf("  RAW COST MISMATCH trial %d\n", trial);
    }
    check(mismatches == 0, "500 random assignments, plugin == full recompute");
    check(costMismatches == 0,
          "500 random assignments, each constraint's unit costs sum to the full recompute's raw "
          "total");
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (b) plugin incremental == full recompute
// -------------------------------------------------------------------------
void walkIncremental(bool shaped) {
    const std::string label = shaped ? "shaped assembly" : "default assembly";
    BinPackingProblem p = randomInstance(30, 17, 4, 25);
    std::mt19937_64 rng(31);
    randomize(p, rng, 6, 0.0);
    ScoreCalculator::prepare(p);
    DecomposedCalculator calculator;
    assemble(calculator, shaped);
    optimaru::Editor<BinPackingProblem> editor(p, calculator);
    BinPackingProblem shadow = p;
    const int n = p.itemCount();
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    int mismatches = 0;
    int costMismatches = 0;
    std::vector<int> nonZero(kConstraintCount, 0);
    const int steps = 5000;
    for (int step = 0; step < steps; ++step) {
        const double r = unit(rng);
        if (r < 0.6) {
            const int item = static_cast<int>(rng() % n);
            editor.assign(item, unit(rng) < 0.1 ? -1 : static_cast<int>(rng() % 6));
        } else if (r < 0.9) {
            const int a = static_cast<int>(rng() % n);
            const int b = static_cast<int>(rng() % n);
            const int va = p.items[a].bin;
            const int vb = p.items[b].bin;
            editor.begin_batch();
            editor.assign(a, vb);
            editor.assign(b, va);
            editor.end_batch();
        } else {
            const int from = static_cast<int>(rng() % 6);
            const int to = static_cast<int>(rng() % 6);
            editor.begin_batch();
            for (int i = 0; i < n; ++i) {
                if (p.items[i].bin == from) editor.assign(i, to);
            }
            editor.end_batch();
        }
        shadow.setAssignment(p.assignment());
        DecomposedCalculator fresh;
        assemble(fresh, shaped);
        const Score full = scoreWith(fresh, shadow);
        const Score incremental = editor.score();
        // The default assembly must also match ScoreCalculator's full recompute.
        const bool recomputeAgrees = shaped || sameScore(full, ScoreCalculator::score(shadow));
        if ((!sameScore(full, incremental) || !recomputeAgrees) && ++mismatches <= 3) {
            std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                        incremental.str().c_str(), full.str().c_str());
        }
        const std::vector<std::vector<double>> costs = unit_costs(calculator);
        const std::vector<std::vector<double>> expected = unit_costs(fresh);
        bool costsAgree = costs == expected;
        if (!shaped)
            costsAgree = costsAgree &&
                         rawTotals(calculator) == asList(ScoreCalculator::rawCosts(shadow));
        if (!costsAgree && ++costMismatches <= 3)
            std::printf("  UNIT COST MISMATCH @step %d\n", step);
        for (std::size_t c = 0; c < expected.size() && c < kConstraintCount; ++c) {
            if (std::any_of(expected[c].begin(), expected[c].end(),
                            [](double cost) { return cost != 0.0; }))
                ++nonZero[c];
        }
    }
    check(mismatches == 0, label + ": " + std::to_string(steps) +
                                   " random moves, plugin incremental == full recompute");
    check(costMismatches == 0, label + ": every unit cost == a fresh assembly's after each move");
    for (std::size_t c = 0; c < kConstraintCount; ++c) {
        check(nonZero[c] > 0, label + ": " + kConstraintNames[c] + " non-zero at " +
                                      std::to_string(nonZero[c]) + " of " + std::to_string(steps) +
                                      " steps");
    }
}

void verifyIncremental() {
    std::printf("== (b) plugin incremental == full recompute, per unit ==\n");
    walkIncremental(false);
    walkIncremental(true);
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (c) partial assemblies
// -------------------------------------------------------------------------
// C = 10: bin 0 = A8(red) B7(red) C3 -> over 8, one extra red; bin 1 = D2;
// conflict A-B together -> 1; 2 bins.
BinPackingProblem everyTermPositive() {
    BinPackingProblem p;
    p.binCapacity = 10;
    p.items = {makeItem("A", 8, 0, "red"), makeItem("B", 7, 0, "red"), makeItem("C", 3, 0),
               makeItem("D", 2, 1)};
    p.conflicts = {{"A", "B"}};
    return p;
}

void verifyPartialAssemblies() {
    std::printf("== (c) partial assemblies ==\n");
    BinPackingProblem p = everyTermPositive();
    struct Case {
        const char* dropped;
        long hard;
        double soft;
    };
    const Case cases[] = {
            {"binCapacityCost", -2, -2.0},
            {"colorConflictCost", -9, -2.0},
            {"itemConflictCost", -9, -2.0},
            {"usedBinsCost", -10, 0.0},
    };
    {
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        check(sameScore(scoreWith(calculator, p), Score{-10, -2.0}),
              "all four: -10hard/-2soft (8 + 1 + 1, 2)");
    }
    for (const Case& c : cases) {
        DecomposedCalculator calculator;
        defaultConstraints().drop(c.dropped).into(calculator);
        const Score score = scoreWith(calculator, p);
        check(sameScore(score, Score{c.hard, c.soft}),
              std::string("without ") + c.dropped + ": " + score.str());
    }
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (d) overrides
// -------------------------------------------------------------------------
void verifyOverrides() {
    std::printf("== (d) weight / level / exponent overrides ==\n");
    {
        // A hand calculation: {A8, B7}, {C3, D2}; capacity soft x3,
        // usedBins hard x2 -> (-4, -15).
        BinPackingProblem p;
        p.binCapacity = 10;
        p.items = {makeItem("A", 8, 0), makeItem("B", 7, 0), makeItem("C", 3, 1),
                   makeItem("D", 2, 1)};
        DecomposedCalculator calculator;
        defaultConstraints()
                .soft("binCapacityCost")
                .weight("binCapacityCost", 3)
                .hard("usedBinsCost")
                .weight("usedBinsCost", 2)
                .into(calculator);
        check(sameScore(scoreWith(calculator, p), Score{-4, -15.0}),
              "capacity soft x3 + usedBins hard x2 -> -4hard/-15soft");
    }
    {
        // Per-bin exponent granularity: red x3 + blue x2 in ONE bin is a
        // raw 3 for that bin, so exponent 2 gives 9 (not 2^2 + 1^2 = 5).
        BinPackingProblem p;
        p.binCapacity = 100;
        p.items = {makeItem("R1", 1, 0, "red"),  makeItem("R2", 1, 0, "red"),
                   makeItem("R3", 1, 0, "red"),  makeItem("B1", 1, 0, "blue"),
                   makeItem("B2", 1, 0, "blue"), makeItem("R4", 1, 1, "red"),
                   makeItem("R5", 1, 1, "red")};
        DecomposedCalculator calculator;
        defaultConstraints()
                .only({"colorConflictCost"})
                .exponent("colorConflictCost", 2.0)
                .into(calculator);
        check(scoreWith(calculator, p).hard == -(9 + 1),
              "colorConflictCost exponent 2: bin 0 -> 9, bin 1 -> 1");
    }
    {
        // Two violated pairs in one bin: raw 2 for the bin -> 4 at exponent 2.
        BinPackingProblem p;
        p.binCapacity = 100;
        p.items = {makeItem("A", 1, 0), makeItem("B", 1, 0), makeItem("C", 1, 0)};
        p.conflicts = {{"A", "B"}, {"B", "C"}};
        DecomposedCalculator calculator;
        defaultConstraints()
                .only({"itemConflictCost"})
                .exponent("itemConflictCost", 2.0)
                .into(calculator);
        check(scoreWith(calculator, p).hard == -4,
              "itemConflictCost exponent 2: two pairs in one bin -> 4");
    }
    {
        // The global: exponent 2 shapes the bin COUNT (3 ** 2 = 9).
        BinPackingProblem p;
        p.binCapacity = 100;
        p.items = {makeItem("A", 1, 0), makeItem("B", 1, 1), makeItem("C", 1, 2)};
        DecomposedCalculator calculator;
        defaultConstraints().only({"usedBinsCost"}).exponent("usedBinsCost", 2.0).into(calculator);
        check(sameScore(scoreWith(calculator, p), Score{0, -9.0}),
              "usedBinsCost exponent 2: 3 bins -> 9");
    }
    {
        // Hard rounding per bin: weight 0.5 on bins over by 1 and 3 rounds
        // each bin half away from zero: round(0.5) + round(1.5) = 1 + 2.
        BinPackingProblem p;
        p.binCapacity = 10;
        p.items = {makeItem("A", 11, 0), makeItem("B", 13, 1)};
        DecomposedCalculator calculator;
        defaultConstraints()
                .only({"binCapacityCost"})
                .weight("binCapacityCost", 0.5)
                .into(calculator);
        check(scoreWith(calculator, p).hard == -3, "fractional hard weight rounds per bin");
    }
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (e) constraint_totals()
// -------------------------------------------------------------------------
void verifyConstraintTotals() {
    std::printf("== (e) constraintTotals() explains the score ==\n");
    BinPackingProblem p = randomInstance(24, 13, 3, 12);
    std::mt19937_64 rng(5);
    randomize(p, rng, 5, 0.0);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    const Score score = scoreWith(calculator, p);
    double hard = 0.0;
    double soft = 0.0;
    for (const optimaru::ConstraintTotal& total : calculator.constraint_totals())
        (total.is_hard ? hard : soft) += total.cost;
    check(std::fabs(-hard - static_cast<double>(score.hard)) < 1e-9 &&
                  std::fabs(-soft - score.soft) < 1e-9,
          "per-constraint totals sum to the reported score");
    check(calculator.constraint_totals().size() == 5, "one total per assembled component");
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (f) ScoreChecks::Full plugin solve
// -------------------------------------------------------------------------
void verifyFullAssertSolve() {
    std::printf("== (f) FULL_ASSERT plugin solve ==\n");
    BinPackingProblem p = randomInstance(18, 23, 3, 8);
    ScoreCalculator::prepare(p);
    // Every component off its defaults; the delta-path ones (colour,
    // conflicts) at exponent != 1.
    auto shaped = [] {
        return defaultConstraints()
                .weight("usedBinsCost", 2)
                .exponent("binCapacityCost", 2.0)
                .exponent("colorConflictCost", 2.0)
                .exponent("itemConflictCost", 3.0);
    };
    DecomposedCalculator calculator;
    shaped().into(calculator);
    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    config.ruin_recreate_unimproved_step_trigger = 200;
    config.ruin_recreate_polish_steps = 100;
    config.ruin_recreate_as_move_weight = 0.05;
    bool corrupted = false;
    try {
        Solver(config).solve(p, calculator);
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  ScoreCorruptionError: %s\n", e.what());
    }
    check(!corrupted, "2s FULL_ASSERT plugin solve without score corruption");
    if (!corrupted) {
        DecomposedCalculator fresh;
        shaped().into(fresh);
        check(sameScore(p.score, scoreWith(fresh, p)),
              "reported score == a fresh assembly on the result");
        check(std::all_of(p.items.begin(), p.items.end(),
                          [](const Item& item) { return item.bin >= 0; }),
              "every item assigned");
    }
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (g) builder
// -------------------------------------------------------------------------
void verifyAssemblyBuilder() {
    std::printf("== (g) defaultConstraints() builder ==\n");
    BinPackingProblem p = randomInstance(20, 41, 3, 10);
    std::mt19937_64 rng(2);
    randomize(p, rng, 4, 0.0);

    DecomposedCalculator named;
    defaultConstraints()
            .weight("usedBinsCost", 4)
            .soft("binCapacityCost")
            .drop("colorConflictCost")
            .into(named);

    DecomposedCalculator byHand;
    auto capacity = std::make_unique<BinCapacityCost>();
    capacity->set_level(optimaru::Level::Soft);
    byHand.add(std::move(capacity));
    byHand.emplace<ItemConflictCost>();
    byHand.emplace<UsedBinsCost>(4.0);

    check(sameScore(scoreWith(named, p), scoreWith(byHand, p)),
          "named edits == the same assembly built by hand");
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (h) raw costs by hand
// -------------------------------------------------------------------------
std::vector<double> rawCosts(BinPackingProblem p, const std::string& name) {
    ScoreCalculator::prepare(p);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(p);
    calculator.score();
    for (const auto& entry : calculator.constraint_costs()) {
        if (entry.name == name) return entry.unit_costs;
    }
    return {};
}

BinPackingProblem fourItems(const std::vector<int>& bins) {
    BinPackingProblem p;
    p.binCapacity = 10;
    p.items = {makeItem("A", 8), makeItem("B", 7), makeItem("C", 3), makeItem("D", 2)};
    p.setAssignment(bins);
    return p;
}

void verifyRawCostsByHand() {
    std::printf("== (h) raw costs by hand ==\n");
    // binCapacityCost: one entry per bin 0..n-1.
    check(rawCosts(fourItems({0, 0, 1, 1}), "binCapacityCost") == std::vector<double>{5, 0, 0, 0},
          "binCapacityCost: {A8,B7} over by 5 -> [5, 0, 0, 0]");
    check(rawCosts(fourItems({0, 1, 1, 0}), "binCapacityCost") == std::vector<double>{0, 0, 0, 0},
          "binCapacityCost: both bins exactly full -> [0, 0, 0, 0]");
    // usedBinsCost: one global entry.
    check(rawCosts(fourItems({0, 0, 1, 1}), "usedBinsCost") == std::vector<double>{2},
          "usedBinsCost: 2 bins -> [2]");
    check(rawCosts(fourItems({-1, -1, -1, -1}), "usedBinsCost") == std::vector<double>{0},
          "usedBinsCost: nothing assigned -> [0]");
    // loadBalanceCost: 20 of weight on capacity 10 fits 2 bins at best, so the
    // even share is 10.
    check(rawCosts(fourItems({0, 0, 1, 1}), "loadBalanceCost") == std::vector<double>{0, 5, 0, 0},
          "loadBalanceCost: {C3,D2} is 5 short of the share -> [0, 5, 0, 0]");
    check(rawCosts(fourItems({0, 1, 2, 2}), "loadBalanceCost") == std::vector<double>{2, 3, 5, 0},
          "loadBalanceCost: {A8} {B7} {C3,D2} -> [2, 3, 5, 0], the empty bin costs 0");
    check(rawCosts(fourItems({0, 1, 1, 0}), "loadBalanceCost") == std::vector<double>{0, 0, 0, 0},
          "loadBalanceCost: both bins carry 10 -> [0, 0, 0, 0]");
    {
        BinPackingProblem p;
        p.binCapacity = 20;
        p.items = {makeItem("A", 3, 0, "red"), makeItem("B", 4, 0, "red"),
                   makeItem("C", 5, 0, "blue")};
        p.conflicts = {{"A", "C"}};
        check(rawCosts(p, "colorConflictCost") == std::vector<double>{1, 0, 0},
              "colorConflictCost: red red blue in bin 0 -> [1, 0, 0]");
        check(rawCosts(p, "itemConflictCost") == std::vector<double>{1, 0, 0},
              "itemConflictCost: A-C in bin 0 -> [1, 0, 0]");
        p.setAssignment({0, 1, 1});
        check(rawCosts(p, "colorConflictCost") == std::vector<double>{0, 0, 0},
              "colorConflictCost: the reds split -> [0, 0, 0]");
        check(rawCosts(p, "itemConflictCost") == std::vector<double>{0, 0, 0},
              "itemConflictCost: A and C apart -> [0, 0, 0]");
    }
    {
        BinPackingProblem p;
        p.binCapacity = 100;
        p.items = {makeItem("R1", 1, 1, "red"), makeItem("R2", 1, 1, "red"),
                   makeItem("R3", 1, 1, "red"), makeItem("B1", 1, 1, "blue"),
                   makeItem("B2", 1, 1, "blue")};
        p.conflicts = {{"R1", "B1"}, {"B1", "R1"}, {"R2", "B2"}};
        check(rawCosts(p, "colorConflictCost") == std::vector<double>{0, 3, 0, 0, 0},
              "colorConflictCost: red x3 + blue x2 in bin 1 -> 2 + 1");
        check(rawCosts(p, "itemConflictCost") == std::vector<double>{0, 3, 0, 0, 0},
              "itemConflictCost: a duplicated pair counts per listing -> 3");
    }
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (i) catalog and guards
// -------------------------------------------------------------------------
bool throwsInvalid(const std::function<void()>& edit) {
    try {
        edit();
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

template <typename Component>
bool rowIs(const optimaru::ConstraintInfo& row, const char* name, optimaru::Level level,
           double weight, bool global) {
    return row.name == name && row.default_level == Component::kDefaultLevel &&
           row.default_weight == Component::kDefaultWeight && row.default_level == level &&
           row.default_weight == weight && row.level_flippable && !row.reward &&
           row.is_global == global && row.default_enabled;
}

void verifyCatalog() {
    std::printf("== (i) catalog and guards ==\n");
    const auto rows = defaultConstraints().info();
    check(rows.size() == 5 &&
                  rowIs<BinCapacityCost>(rows[0], "binCapacityCost", optimaru::Level::Hard, 1.0,
                                         false) &&
                  rowIs<ColorConflictCost>(rows[1], "colorConflictCost", optimaru::Level::Hard, 1.0,
                                           false) &&
                  rowIs<ItemConflictCost>(rows[2], "itemConflictCost", optimaru::Level::Hard, 1.0,
                                          false) &&
                  rows[3].name == "loadBalanceCost" &&
                  rows[3].default_level == optimaru::Level::Soft && rows[3].default_weight == 0.0 &&
                  !rows[3].default_enabled &&
                  rowIs<UsedBinsCost>(rows[4], "usedBinsCost", optimaru::Level::Soft, 1.0, true),
          "info(): capacity/colour/conflict hard 1, loadBalance soft 0 (off), usedBins "
          "soft 1 (global); no reward, all but loadBalance default-enabled");
    check(!throwsInvalid([] { defaultConstraints().soft("binCapacityCost"); }) &&
                  !throwsInvalid([] { defaultConstraints().hard("usedBinsCost"); }),
          "every level flips both ways");
    check(throwsInvalid([] { defaultConstraints().weight("usedBinsCost", -1.0); }),
          "a negative weight is refused");
    check(throwsInvalid([] { defaultConstraints().exponent("itemConflictCost", 0.0); }),
          "a non-positive exponent is refused");
    check(throwsInvalid([] { defaultConstraints().drop("noSuchCost"); }),
          "an unknown name is refused");
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (j) the macro moves on the plugin path
// -------------------------------------------------------------------------
template <typename Move>
void walkMacroMove(Move& move, const std::string& label, bool shaped) {
    BinPackingProblem p = randomInstance(40, 43, 5, 30);
    std::mt19937_64 rng(59);
    randomize(p, rng, 40, 0.0);
    ScoreCalculator::prepare(p);
    DecomposedCalculator calculator;
    assemble(calculator, shaped);
    optimaru::Editor<BinPackingProblem> editor(p, calculator);
    optimaru::Neighborhoods nearby;
    std::vector<int> noLists;
    optimaru::OperatorContext<BinPackingProblem> ctx{editor, nearby, noLists, noLists};
    BinPackingProblem shadow = p;
    const int n = p.itemCount();
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    auto agrees = [&]() -> bool {
        shadow.setAssignment(p.assignment());
        DecomposedCalculator fresh;
        assemble(fresh, shaped);
        const Score full = scoreWith(fresh, shadow);
        return sameScore(editor.score(), full) && unit_costs(calculator) == unit_costs(fresh);
    };

    int applied = 0;
    int undone = 0;
    int mismatches = 0;
    std::vector<int> entities;
    for (int step = 0; step < 3000; ++step) {
        if (unit(rng) < 0.5) {
            editor.assign(static_cast<int>(rng() % n), static_cast<int>(rng() % n));
            continue;
        }
        entities.clear();
        editor.begin_trial();
        if (!move.apply(ctx, rng, entities)) {
            editor.end_trial(false);
            continue;
        }
        ++applied;
        if (!agrees()) ++mismatches;
        const bool keep = unit(rng) < 0.5;
        if (!keep) {
            editor.begin_rollback();
            move.undo_last(ctx);
            ++undone;
        }
        editor.end_trial(keep);
        if (!agrees()) ++mismatches;
    }
    check(mismatches == 0 && applied > 500 && undone > 150,
          label + (shaped ? " (shaped)" : " (default)") + ": " + std::to_string(applied) +
                  " applied, " + std::to_string(undone) +
                  " undone, plugin incremental == a fresh assembly after each");
}

void verifyMacroMoves() {
    std::printf("== (j) macro moves on the plugin path ==\n");
    for (bool shaped : {false, true}) {
        EmptyBinMove empty(3);
        walkMacroMove(empty, "EmptyBinMove", shaped);
        RepackMove repack(3, 2);
        walkMacroMove(repack, "RepackMove(3, 2)", shaped);
        TradeMove trade(3);
        walkMacroMove(trade, "TradeMove", shaped);
    }
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (k) Repeated components and offsets. A repeat is a fresh copy of a
// default component (another defaultConstraints(), the one name kept, its
// knobs re-stated) appended with add_instances(), as the Python bindings
// build it from a pick list.
// -------------------------------------------------------------------------
ConstraintAssembly copyOf(const std::string& name) {
    ConstraintAssembly copy = defaultConstraints();
    copy.only({name});
    return copy;
}

Score scoreOf(ConstraintAssembly assembly, BinPackingProblem p) {
    DecomposedCalculator calculator;
    assembly.into(calculator);
    return scoreWith(calculator, p);
}

// The defaults with two of them shifted, plus repeats of the no-delta
// capacity rule (squared), the delta-path colour and conflict rules (a
// fractional hard threshold, and literal copies on soft: hard refuses the
// literal formula with an offset) and the global bin count (threshold), and
// two repeats on the other level than their default: the conflict rule
// demoted to soft (literal, fractional weight) and the bin count promoted to
// hard (threshold).
ConstraintAssembly repeatedAssembly() {
    ConstraintAssembly assembly = defaultConstraints();
    assembly.offset("binCapacityCost", 2.0);
    assembly.offset("usedBinsCost", 1.0).clip("usedBinsCost", false);
    assembly.add_instances(std::move(copyOf("binCapacityCost")
                                             .weight("binCapacityCost", 0.5)
                                             .exponent("binCapacityCost", 2.0)));
    assembly.add_instances(std::move(copyOf("colorConflictCost")
                                             .weight("colorConflictCost", 3.0)
                                             .offset("colorConflictCost", 0.5)));
    assembly.add_instances(std::move(copyOf("colorConflictCost")
                                             .soft("colorConflictCost")
                                             .weight("colorConflictCost", 3.0)
                                             .offset("colorConflictCost", 0.5)
                                             .clip("colorConflictCost", false)));
    assembly.add_instances(std::move(copyOf("itemConflictCost")
                                             .soft("itemConflictCost")
                                             .exponent("itemConflictCost", 2.0)
                                             .offset("itemConflictCost", -1.0)
                                             .clip("itemConflictCost", false)));
    assembly.add_instances(std::move(
            copyOf("usedBinsCost").weight("usedBinsCost", 0.25).offset("usedBinsCost", 3.0)));
    assembly.add_instances(std::move(copyOf("itemConflictCost")
                                             .soft("itemConflictCost")
                                             .weight("itemConflictCost", 1.5)
                                             .offset("itemConflictCost", 1.0)
                                             .clip("itemConflictCost", false)));
    assembly.add_instances(std::move(copyOf("usedBinsCost")
                                             .hard("usedBinsCost")
                                             .weight("usedBinsCost", 2.0)
                                             .offset("usedBinsCost", 4.0)));
    return assembly;
}

void verifyRepeatsAndOffsets() {
    std::printf("== (k) Repeated components, offset / clip ==\n");
    {
        // everyTermPositive(), n = 4 bins: capacity [8, 0, 0, 0], colour
        // [1, 0, 0, 0], conflicts [1, 0, 0, 0], 2 bins used.
        ConstraintAssembly assembly = copyOf("usedBinsCost");
        assembly.add_instances(std::move(
                copyOf("usedBinsCost").weight("usedBinsCost", 10.0).offset("usedBinsCost", 1.0)));
        BinPackingProblem p = everyTermPositive();
        DecomposedCalculator calculator;
        assembly.into(calculator);
        check(sameScore(scoreWith(calculator, p), Score{0, -12.0}),
              "used bins + 10 x (used - 1): -12 soft");
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 2 && entries[0].unit_costs == entries[1].unit_costs &&
                      entries[1].weight == 10.0 && entries[1].offset == 1.0 &&
                      entries[0].offset == 0.0 && entries[1].default_weight == 1.0,
              "two global instances, the same count, each with its own knobs");
        ConstraintAssembly capacity = copyOf("binCapacityCost");
        capacity.add_instances(std::move(copyOf("binCapacityCost")
                                                 .weight("binCapacityCost", 0.5)
                                                 .exponent("binCapacityCost", 2.0)));
        check(sameScore(scoreOf(std::move(capacity), everyTermPositive()), Score{-40, 0.0}),
              "capacity + 0.5 x capacity^2 per bin: -(8 + 32)");
    }
    {
        // Each instance on its own level: the soft default bin count (2) next
        // to a hard repeat, 2 x (2 - 1) beyond its offset.
        ConstraintAssembly assembly = copyOf("usedBinsCost");
        assembly.add_instances(std::move(copyOf("usedBinsCost")
                                                 .hard("usedBinsCost")
                                                 .weight("usedBinsCost", 2.0)
                                                 .offset("usedBinsCost", 1.0)));
        BinPackingProblem p = everyTermPositive();
        DecomposedCalculator calculator;
        assembly.into(calculator);
        check(sameScore(scoreWith(calculator, p), Score{-2, -2.0}),
              "soft bin count + a hard repeat beyond 1: -2 hard / -2 soft");
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 2 && entries[0].level == optimaru::Level::Soft &&
                      entries[1].level == optimaru::Level::Hard &&
                      entries[1].default_level == optimaru::Level::Soft,
              "the repeat reports its own level, the default stays soft");
        // The hard colour rule with a soft literal repeat: 0.5 x (x - 1) per
        // bin, 0 on bin 0 and -0.5 on each of the three others.
        ConstraintAssembly colour = copyOf("colorConflictCost");
        colour.add_instances(std::move(copyOf("colorConflictCost")
                                               .soft("colorConflictCost")
                                               .weight("colorConflictCost", 0.5)
                                               .offset("colorConflictCost", 1.0)
                                               .clip("colorConflictCost", false)));
        check(sameScore(scoreOf(std::move(colour), everyTermPositive()), Score{-1, 1.5}),
              "hard colour + a soft literal repeat: -1 hard / +1.5 soft");
    }
    {
        const BinPackingProblem p = everyTermPositive();
        check(sameScore(scoreOf(copyOf("binCapacityCost").offset("binCapacityCost", 3.0), p),
                        Score{-5, 0.0}),
              "capacity threshold offset 3: 8 - 3");
        // The literal formula with an offset is refused on hard (the per-bin
        // rules' default), so its numbers are checked on soft.
        check(sameScore(scoreOf(copyOf("binCapacityCost")
                                        .soft("binCapacityCost")
                                        .offset("binCapacityCost", 3.0)
                                        .clip("binCapacityCost", false),
                                p),
                        Score{0, 4.0}),
              "soft capacity literal offset 3: (8 - 3) + 3 x (0 - 3), every bin");
        check(sameScore(scoreOf(copyOf("binCapacityCost").offset("binCapacityCost", -1.0), p),
                        Score{-9, 0.0}),
              "capacity threshold offset -1 adds to the non-zero bin only");
        check(sameScore(scoreOf(copyOf("binCapacityCost")
                                        .soft("binCapacityCost")
                                        .offset("binCapacityCost", -1.0)
                                        .clip("binCapacityCost", false),
                                p),
                        Score{0, -12.0}),
              "soft capacity literal offset -1 adds to every bin: 9 + 3");
        // A hard threshold offset rounds per bin: (1 - 0.5) x 3 = 1.5 -> 2,
        // the empty bins stay 0. The literal pick on soft is not rounded:
        // 1.5 + 3 x (0 - 0.5) x 3.
        check(sameScore(scoreOf(copyOf("colorConflictCost")
                                        .weight("colorConflictCost", 3.0)
                                        .offset("colorConflictCost", 0.5),
                                p),
                        Score{-2, 0.0}),
              "colour threshold offset 0.5 at weight 3, rounded per bin: -2 hard");
        check(sameScore(scoreOf(copyOf("colorConflictCost")
                                        .soft("colorConflictCost")
                                        .weight("colorConflictCost", 3.0)
                                        .offset("colorConflictCost", 0.5)
                                        .clip("colorConflictCost", false),
                                p),
                        Score{0, 3.0}),
              "soft colour literal offset 0.5 at weight 3: -(1.5 - 4.5)");
        check(sameScore(scoreOf(copyOf("usedBinsCost")
                                        .offset("usedBinsCost", 5.0)
                                        .clip("usedBinsCost", false),
                                p),
                        Score{0, 3.0}),
              "used bins literal offset 5: 2 - 5, a reward");
    }
    {
        // On hard the literal formula with an offset is refused at reset,
        // whichever sign and setter order, for a hard default per-bin rule
        // and for the soft bin count moved to hard: +3 would reward the three
        // empty bins (+4 hard on an overloaded bin, a feasible-looking
        // score), -1 would charge bins that hold no violation.
        auto refusal = [](const std::string& name) {
            return "Constraint '" + name +
                   "' cannot use clip=false with a non-zero offset on a level that counts "
                   "toward the hard score (hard 0 must mean no violation)";
        };
        auto resetRefusal = [](ConstraintAssembly assembly) {
            try {
                scoreOf(std::move(assembly), everyTermPositive());
            } catch (const std::logic_error& error) {
                return std::string(error.what());
            }
            return std::string();
        };
        check(resetRefusal(copyOf("binCapacityCost")
                                   .offset("binCapacityCost", 3.0)
                                   .clip("binCapacityCost", false)) == refusal("binCapacityCost") &&
                      resetRefusal(copyOf("binCapacityCost")
                                           .clip("binCapacityCost", false)
                                           .offset("binCapacityCost", -1.0)) ==
                              refusal("binCapacityCost"),
              "capacity literal offset +3 / -1 on hard: refused at reset");
        check(resetRefusal(copyOf("itemConflictCost")
                                   .offset("itemConflictCost", 1.0)
                                   .clip("itemConflictCost", false)) == refusal("itemConflictCost"),
              "item conflict (a delta-path rule) literal offset on hard: refused at reset");
        check(resetRefusal(copyOf("usedBinsCost")
                                   .offset("usedBinsCost", 5.0)
                                   .clip("usedBinsCost", false)
                                   .hard("usedBinsCost")) == refusal("usedBinsCost"),
              "used bins literal offset moved to hard afterwards: refused at reset");
        ConstraintAssembly repeated = copyOf("binCapacityCost");
        repeated.add_instances(std::move(copyOf("binCapacityCost")
                                                 .offset("binCapacityCost", 3.0)
                                                 .clip("binCapacityCost", false)));
        check(resetRefusal(std::move(repeated)) == refusal("binCapacityCost"),
              "a hard literal repeat next to the default: refused at reset");
        check(resetRefusal(copyOf("binCapacityCost").offset("binCapacityCost", 3.0)).empty() &&
                      resetRefusal(copyOf("binCapacityCost").clip("binCapacityCost", false))
                              .empty() &&
                      resetRefusal(copyOf("binCapacityCost")
                                           .offset("binCapacityCost", 3.0)
                                           .clip("binCapacityCost", false)
                                           .soft("binCapacityCost"))
                              .empty(),
              "capacity: a threshold offset or clip=false with offset 0 on hard, and the literal "
              "offset on soft, are allowed");
    }
    {
        // Random walk over variable changes, swaps, bin merges and the two
        // macro moves (kept or rolled back): incremental == a fresh
        // calculator of the same assembly after every step.
        BinPackingProblem p = randomInstance(30, 17, 4, 25);
        std::mt19937_64 rng(77);
        randomize(p, rng, 8, 0.0);
        ScoreCalculator::prepare(p);
        DecomposedCalculator calculator;
        repeatedAssembly().into(calculator);
        optimaru::Editor<BinPackingProblem> editor(p, calculator);
        optimaru::Neighborhoods nearby;
        std::vector<int> noLists;
        optimaru::OperatorContext<BinPackingProblem> ctx{editor, nearby, noLists, noLists};
        EmptyBinMove empty(3);
        RepackMove repack(3, 2);
        BinPackingProblem shadow = p;
        const int n = p.itemCount();
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        int mismatches = 0;
        int macroApplied = 0;
        double drift = 0.0;
        std::vector<int> entities;
        auto agrees = [&]() -> bool {
            shadow.setAssignment(p.assignment());
            DecomposedCalculator fresh;
            repeatedAssembly().into(fresh);
            const Score full = scoreWith(fresh, shadow);
            const Score incremental = editor.score();
            drift = std::max(drift, std::fabs(full.soft - incremental.soft));
            // The engine's ScoreChecks::Full rule (scores_agree): hard exact, soft
            // within 1e-6 (the fractional weights accumulate a few ulps).
            return optimaru::scores_agree(incremental, full);
        };
        const int steps = 3000;
        for (int step = 0; step < steps; ++step) {
            const double r = unit(rng);
            if (r < 0.5) {
                const int item = static_cast<int>(rng() % n);
                editor.assign(item, unit(rng) < 0.1 ? -1 : static_cast<int>(rng() % 8));
            } else if (r < 0.7) {
                const int a = static_cast<int>(rng() % n);
                const int b = static_cast<int>(rng() % n);
                const int va = p.items[a].bin;
                const int vb = p.items[b].bin;
                editor.begin_batch();
                editor.assign(a, vb);
                editor.assign(b, va);
                editor.end_batch();
            } else {
                // Macro moves need every item placed.
                for (int i = 0; i < n; ++i) {
                    if (p.items[i].bin < 0) editor.assign(i, static_cast<int>(rng() % n));
                }
                entities.clear();
                editor.begin_trial();
                const bool applied = r < 0.85 ? empty.apply(ctx, rng, entities)
                                              : repack.apply(ctx, rng, entities);
                if (!applied) {
                    editor.end_trial(false);
                    continue;
                }
                ++macroApplied;
                if (!agrees() && ++mismatches <= 3)
                    std::printf("  MISMATCH after a macro move @step %d\n", step);
                const bool keep = unit(rng) < 0.5;
                if (!keep) {
                    editor.begin_rollback();
                    if (r < 0.85)
                        empty.undo_last(ctx);
                    else
                        repack.undo_last(ctx);
                }
                editor.end_trial(keep);
            }
            if (!agrees() && ++mismatches <= 3) std::printf("  MISMATCH @step %d\n", step);
        }
        std::printf("    largest soft drift %.3g, %d macro moves applied\n", drift, macroApplied);
        check(mismatches == 0 && macroApplied > 100,
              std::to_string(steps) +
                      " random moves with repeated, shifted components on both levels: incremental "
                      "== fresh");
    }
    {
        BinPackingProblem p = randomInstance(18, 23, 3, 8);
        ScoreCalculator::prepare(p);
        DecomposedCalculator calculator;
        repeatedAssembly().into(calculator);
        Solver::Config config;
        config.time_limit = std::chrono::seconds(2);
        config.seed = 5;
        config.score_checks = optimaru::ScoreChecks::Full;
        config.ruin_recreate_unimproved_step_trigger = 200;
        config.ruin_recreate_polish_steps = 100;
        config.ruin_recreate_as_move_weight = 0.05;
        bool corrupted = false;
        try {
            Solver(config).solve(p, calculator);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreCorruptionError: %s\n", e.what());
        }
        check(!corrupted, "2s FULL_ASSERT solve with repeated, shifted components");
        DecomposedCalculator fresh;
        repeatedAssembly().into(fresh);
        check(!corrupted && optimaru::scores_agree(p.score, scoreWith(fresh, p)),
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
    verifyMacroMoves();
    verifyRepeatsAndOffsets();
    if (failures == 0) {
        std::printf("All bin-packing plugin checks PASSED.\n");
        return 0;
    }
    std::printf("%d bin-packing plugin check(s) FAILED.\n", failures);
    return 1;
}
