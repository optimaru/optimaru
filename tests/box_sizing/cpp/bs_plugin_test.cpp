// Tests of the constraint components and the assembly (bs/constraints.hpp).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "bs/constraints.hpp"
#include "bs/model/domain.hpp"
#include "bs/score/calculation/score_calculator.hpp"
#include "bs/solver.hpp"
#include "bs_fixtures.hpp"
#include "bs_reference.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/testing/check.hpp"

using namespace bs;
using namespace bs_fixtures;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;
using optimaru::testing::sameScore;
using optimaru::testing::throwsInvalid;

Score scoreWith(DecomposedCalculator& calculator, BoxSizingProblem& problem) {
    ScoreCalculator::prepare(problem);
    calculator.rebuild(problem);
    return calculator.score();
}

Score scoreWith(ConstraintAssembly assembly, BoxSizingProblem& problem) {
    DecomposedCalculator calculator;
    assembly.into(calculator);
    return scoreWith(calculator, problem);
}

// The defaults, one that is off by default at a weight too, so that a wrong cost shows.
ConstraintAssembly everyConstraint() {
    ConstraintAssembly assembly = defaultConstraints();
    for (const auto& row : defaultConstraints().info())
        if (!row.default_enabled) assembly.weight(row.name, 1.0);
    assembly.weight("boxTypeCost", 1500.0);
    assembly.weight("boardAreaCost", 30.0);
    assembly.weight("shippingCost", 200000.0);
    return assembly;
}

std::vector<std::vector<double>> unitCosts(const DecomposedCalculator& calculator) {
    std::vector<std::vector<double>> costs;
    for (const auto& entry : calculator.constraint_costs()) costs.push_back(entry.unit_costs);
    return costs;
}

void randomAssignment(BoxSizingProblem& problem, std::mt19937_64& rng) {
    for (Parcel& parcel : problem.parcels) {
        parcel.box = static_cast<int>(rng() % (problem.boxes.size() + 1)) - 1;  // -1 too
    }
}

// The default assembly == the independent scorer, on random plans with some left unassigned.
void verifyAssemblyParity() {
    std::printf("== Default assembly == the reference ==\n");
    for (double costStep : {0.0, 250.0, 0.37}) {
        BoxSizingProblem p = randomInstance(10, 50, 4, 9, costStep);
        p.boxes[3].required = true;
        p.boxes[5].maxWeight = 6000;
        std::mt19937_64 rng(4);
        int mismatches = 0;
        const int rounds = 300;
        for (int round = 0; round < rounds; ++round) {
            randomAssignment(p, rng);
            DecomposedCalculator calculator;
            addDefaultConstraints(calculator);
            const Score plugin = scoreWith(calculator, p);
            const Score expected = reference::score(p);
            // Whole costs: every sum is exact.
            const bool same = costStep == 0.37 ? optimaru::scores_agree(plugin, expected)
                                               : plugin == expected;
            if (!same) ++mismatches;
        }
        check(mismatches == 0, std::to_string(rounds) + " random assignments, cost step " +
                                       std::to_string(costStep) + ": the same score");
    }
    std::printf("\n");
}

// Random walk with every constraint picked: the score and every raw cost equal those of an assembly
// built from nothing.
void verifyIncremental() {
    std::printf("== (a) Incremental == fresh recompute ==\n");
    BoxSizingProblem p = randomInstance(9, 40, 3, 13, 250.0);
    p.boxes[2].required = true;
    p.boxes[4].maxWeight = 5000;
    addRates(p);
    ScoreCalculator::prepare(p);
    DecomposedCalculator calculator;
    everyConstraint().into(calculator);
    optimaru::Editor<BoxSizingProblem> editor(p, calculator);
    std::mt19937_64 rng(99);
    int mismatches = 0;
    int costMismatches = 0;
    int referenceMismatches = 0;
    const int steps = 4000;
    for (int step = 0; step < steps; ++step) {
        const int parcel = static_cast<int>(rng() % p.parcels.size());
        const int box = static_cast<int>(rng() % (p.boxes.size() + 1)) - 1;
        if (step % 7 == 0) {  // a batch of two writes, as the moves on the set of sizes make
            editor.begin_batch();
            editor.assign(parcel, box);
            editor.assign(static_cast<int>(rng() % p.parcels.size()), box);
            editor.end_batch();
        } else {
            editor.assign(parcel, box);
        }
        BoxSizingProblem shadow = p;
        DecomposedCalculator fresh;
        everyConstraint().into(fresh);
        if (!(editor.score() == scoreWith(fresh, shadow))) ++mismatches;
        BoxSizingProblem copy = p;
        if (!(ScoreCalculator::score(copy) == reference::score(copy))) ++referenceMismatches;
        if (unitCosts(calculator) != unitCosts(fresh)) ++costMismatches;
    }
    check(mismatches == 0, std::to_string(steps) + " random moves: incremental == fresh");
    check(costMismatches == 0, "and so is every raw cost");
    check(referenceMismatches == 0, "the default score == the reference after each move");
    std::printf("\n");
}

std::vector<double> rawCosts(BoxSizingProblem& problem, const std::string& name) {
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    scoreWith(calculator, problem);
    for (const auto& entry : calculator.constraint_costs()) {
        if (entry.name == name) return entry.unit_costs;
    }
    return {};
}

// B0 300 x 200 x 100 (carries 1,000, cost 2.5), B1 400 x 300 x 200 (required).
BoxSizingProblem twoBoxes() {
    BoxSizingProblem p;
    addBox(p, 300, 200, 100, /*maxWeight*/ 1000, /*cost*/ 2.5);
    addBox(p, 400, 300, 200, std::nullopt, 0.0, /*required*/ true);
    return p;
}

void verifyRawCostsByHand() {
    std::printf("== (b) Raw costs by hand ==\n");
    {
        // (120, 210, 330) against (100, 200, 300): 20 + 10 + 30 = 60.
        BoxSizingProblem p = twoBoxes();
        addParcel(p, 330, 120, 210, 0);
        check(rawCosts(p, "parcelFitCost") == std::vector<double>{60.0, 0.0},
              "parcelFitCost: 20 + 10 + 30 over the sorted sides");
        p.parcels[0].box = 1;
        check(rawCosts(p, "parcelFitCost") == std::vector<double>{0.0, 0.0},
              "parcelFitCost: it fits the larger box");
    }
    {
        BoxSizingProblem p = twoBoxes();
        addParcel(p, 100, 100, 100, 0, /*quantity*/ 9, /*weight*/ 1300);
        addParcel(p, 100, 100, 100, 0, 1, 1000);
        check(rawCosts(p, "boxWeightCost") == std::vector<double>{300.0, 0.0},
              "boxWeightCost: 300 over, the quantity does not multiply");
        p.parcels[0].box = 1;
        check(rawCosts(p, "boxWeightCost") == std::vector<double>{0.0, 0.0},
              "boxWeightCost: a box without a limit");
    }
    {
        // B0 holds 6,000,000; the parcel 3,000,000: 4 x 3,000,000.
        BoxSizingProblem p = twoBoxes();
        addParcel(p, 300, 100, 100, 0, /*quantity*/ 4);
        check(rawCosts(p, "voidVolumeCost") == std::vector<double>{12000000.0, 0.0},
              "voidVolumeCost: 4 x 3,000,000");
        p.parcels[0].height = 200;
        p.prepared = false;  // a fact changed
        check(rawCosts(p, "voidVolumeCost") == std::vector<double>{0.0, 0.0},
              "voidVolumeCost: a parcel that fills its box");
    }
    {
        BoxSizingProblem p = twoBoxes();
        addParcel(p, 100, 100, 100, 0, /*quantity*/ 4);
        addParcel(p, 100, 100, 100, 0, /*quantity*/ 2);
        addParcel(p, 100, 100, 100, 1, /*quantity*/ 50);
        check(rawCosts(p, "boxCost") == std::vector<double>{15.0, 0.0},
              "boxCost: 6 shipments x 2.5, and a box without a cost");
    }
    {
        // B0: 2 (300 x 200 + 300 x 100 + 200 x 100) = 220,000; B1: 520,000.
        BoxSizingProblem p = twoBoxes();
        addParcel(p, 100, 100, 100, 0, /*quantity*/ 4);
        addParcel(p, 100, 100, 100, 1, /*quantity*/ 3);
        check(rawCosts(p, "boardAreaCost") == std::vector<double>{880000.0, 1560000.0},
              "boardAreaCost: 4 x 220,000 and 3 x 520,000");
    }
    {
        // Divisor 5,000: B0 (6,000,000 mm3) bills at least 1,200 g, B1 (24,000,000) 4,800 g. The
        // breaks are at 1,000, 2,000 and 5,000 g.
        BoxSizingProblem p = twoBoxes();
        for (Box& box : p.boxes) box.dimDivisor = 5000;
        p.boxes[0].maxWeight.reset();
        p.rateTables.push_back({std::nullopt, {{1000, 4.0}, {2000, 6.0}, {5000, 9.0}}});
        p.rateTables.push_back({std::string("far"), {{1000, 7.0}, {2000, 10.0}, {5000, 15.0}}});
        addParcel(p, 100, 100, 100, 0, /*quantity*/ 2, /*weight*/ 300);   // bills 1,200: 6
        addParcel(p, 100, 100, 100, 0, /*quantity*/ 1, /*weight*/ 1500);  // bills 1,500: 6
        addParcel(p, 100, 100, 100, 1, /*quantity*/ 5, /*weight*/ 300);   // bills 4,800: 9
        addParcel(p, 100, 100, 100, 0, /*quantity*/ 1, /*weight*/ 2500);  // far, bills 2,500: 15
        p.parcels[3].zone = "far";
        check(rawCosts(p, "shippingCost") == std::vector<double>{2 * 6.0 + 6.0 + 15.0, 45.0},
              "shippingCost: the dimensional weight bills a light parcel, the zone its table");
        check(p.billedWeightPerBox() == std::vector<std::int64_t>{2 * 1200 + 1500 + 2500, 5 * 4800},
              "billedWeightPerBox: quantity x max(weight, dimensional weight)");
        check(p.shippingCostPerBox() == std::vector<double>{33.0, 45.0},
              "shippingCostPerBox: the raw cost, read off the facts");
        p.rateTables.clear();
        p.parcels[3].zone.reset();
        p.prepared = false;
        check(rawCosts(p, "shippingCost") == std::vector<double>{0.0, 0.0},
              "shippingCost: no rate tables, no cost");
    }
    {
        // One size in use and one required: 2 against a limit of 1.
        BoxSizingProblem p = twoBoxes();
        addParcel(p, 100, 100, 100, 0);
        p.maxBoxTypes = 1;
        check(rawCosts(p, "boxTypeLimitCost") == std::vector<double>{1.0} &&
                      rawCosts(p, "boxTypeCost") == std::vector<double>{2.0},
              "boxTypeLimitCost 1 over, boxTypeCost counts 2 (one is required)");
        p.parcels[0].box = 1;
        check(rawCosts(p, "boxTypeLimitCost") == std::vector<double>{0.0} &&
                      rawCosts(p, "boxTypeCost") == std::vector<double>{1.0},
              "everything in the required size: within the limit, 1 size");
        p.maxBoxTypes.reset();
        p.parcels[0].box = 0;
        check(rawCosts(p, "boxTypeLimitCost") == std::vector<double>{0.0},
              "boxTypeLimitCost: no limit, no cost");
    }
    std::printf("\n");
}

void verifyCatalog() {
    std::printf("== (c) Catalog and guards ==\n");
    using optimaru::Level;
    struct Row {
        const char* name;
        Level level;
        double weight;
        bool global;
    };
    const Row expected[] = {{"parcelFitCost", Level::Hard, 1.0, false},
                            {"boxWeightCost", Level::Hard, 1.0, false},
                            {"voidVolumeCost", Level::Soft, 1.0, false},
                            {"boxCost", Level::Soft, 1.0, false},
                            {"boardAreaCost", Level::Soft, 0.0, false},
                            {"shippingCost", Level::Soft, 0.0, false},
                            {"boxTypeLimitCost", Level::Hard, 1.0, true},
                            {"boxTypeCost", Level::Soft, 0.0, true}};
    const auto rows = defaultConstraints().info();
    for (const Row& row : expected) {
        const auto found = std::find_if(rows.begin(), rows.end(),
                                        [&](const auto& info) { return info.name == row.name; });
        check(found != rows.end() && found->default_level == row.level &&
                      found->default_weight == row.weight && found->level_flippable &&
                      !found->reward && found->is_global == row.global &&
                      found->default_enabled == (row.weight != 0.0),
              std::string("info(): ") + row.name + " has its level and weight");
    }
    check(!throwsInvalid([] { defaultConstraints().soft("parcelFitCost"); }) &&
                  !throwsInvalid([] { defaultConstraints().hard("voidVolumeCost"); }),
          "every level flips both ways");
    check(throwsInvalid([] { defaultConstraints().weight("boxCost", -2.0); }),
          "a negative weight is refused");
    check(throwsInvalid([] { defaultConstraints().weight("boxCosts", 2.0); }),
          "a misspelled constraint name throws instead of doing nothing");
    std::printf("\n");
}

void verifyOverrides() {
    std::printf("== (d) Partial assemblies and overrides ==\n");
    // B0 carries 1,000 at cost 2.5, B1 is required. P0 (x4, 1,300 g) in B0: 300 over the weight,
    // void 4 x 5,000,000, cost 4 x 2.5 = 10. Two sizes.
    BoxSizingProblem p = twoBoxes();
    addParcel(p, 100, 100, 100, 0, /*quantity*/ 4, /*weight*/ 1300);
    {
        const Score score = scoreWith(defaultConstraints(), p);
        check(score.hard == -300 && score.soft == -20000010.0, "the defaults: -300 / -20000010");
    }
    {
        const Score score = scoreWith(std::move(defaultConstraints().only({"boxCost"})), p);
        check(score.hard == 0 && score.soft == -10.0, "only boxCost");
    }
    {
        const Score score = scoreWith(
                std::move(defaultConstraints().weight("boxCost", 1000.0).drop("voidVolumeCost")),
                p);
        check(score.hard == -300 && score.soft == -10000.0, "boxCost x 1000, no void");
    }
    {
        const Score score = scoreWith(
                std::move(defaultConstraints().soft("boxWeightCost").weight("boxWeightCost", 2.0)),
                p);
        check(score.hard == 0 && score.soft == -20000610.0, "boxWeightCost soft at weight 2");
    }
    {
        // boxTypeCost at 50: 2 sizes -> 100; squared: 4 -> 200.
        const Score linear = scoreWith(
                std::move(defaultConstraints().only({"boxTypeCost"}).weight("boxTypeCost", 50.0)),
                p);
        const Score squared = scoreWith(std::move(defaultConstraints()
                                                          .only({"boxTypeCost"})
                                                          .weight("boxTypeCost", 50.0)
                                                          .exponent("boxTypeCost", 2.0)),
                                        p);
        check(linear.soft == -100.0 && squared.soft == -200.0,
              "boxTypeCost: 50 per size; its exponent shapes the count");
    }
    {
        // The void again, squared beyond 1,000,000 per box, at 1e-9.
        ConstraintAssembly assembly = defaultConstraints();
        ConstraintAssembly repeat = defaultConstraints();
        repeat.only({"voidVolumeCost"});
        repeat.weight("voidVolumeCost", 1e-9)
                .exponent("voidVolumeCost", 2.0)
                .offset("voidVolumeCost", 1000000.0);
        assembly.add_instances(std::move(repeat));
        const Score score = scoreWith(std::move(assembly), p);
        const double expected = -(20000010.0 + 1e-9 * 19000000.0 * 19000000.0);
        check(score.hard == -300 && std::fabs(score.soft - expected) < 1e-6,
              "a second voidVolumeCost pick with an exponent and an offset adds up");
    }
    std::printf("\n");
}

// boxTypeCost is the fixed cost of one more size: a solve with it stocks fewer.
void verifyBoxTypeCost() {
    std::printf("== (e) boxTypeCost: the fixed cost of a size ==\n");
    const auto solveWith = [](double typeWeight) {
        BoxSizingProblem p = randomInstance(16, 120, 0, 31);
        Solver::Config config;
        config.time_limit = std::chrono::seconds(20);
        config.step_limit = 4000;
        config.seed = 2;
        DecomposedCalculator calculator;
        defaultConstraints().weight("boxTypeCost", typeWeight).into(calculator);
        Solver(config).solve(p, calculator);
        return p;
    };
    const BoxSizingProblem free = solveWith(0.0);
    const BoxSizingProblem dear = solveWith(5.0e8);
    std::printf("    sizes: %d at no fixed cost, %d at 5e8 per size\n", free.boxTypesUsed(),
                dear.boxTypesUsed());
    check(free.score.hard == 0 && dear.score.hard == 0, "both solves are feasible");
    check(dear.boxTypesUsed() < free.boxTypesUsed(), "a fixed cost per size stocks fewer sizes");
    check(dear.voidVolume() >= free.voidVolume(), "and ships at least as much air");
    std::printf("\n");
}

// A solve under ScoreChecks::Full with every constraint and every move of the use case. bs_test
// does the same at the defaults.
void verifyFullAssertSolve() {
    std::printf("== (f) FULL_ASSERT plugin solve ==\n");
    BoxSizingProblem p = randomInstance(10, 40, 3, 21, 250.0);
    addRates(p);
    Solver::Config config;
    config.time_limit = std::chrono::seconds(20);
    config.step_limit = 5000;
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    config.ruin_recreate_unimproved_step_trigger = 200;
    config.ruin_recreate_polish_steps = 100;
    CatalogMoves::for_each(
            [&](auto tag) { config.own_moves.on<typename decltype(tag)::type>() = true; });

    DecomposedCalculator calculator;
    everyConstraint().into(calculator);
    bool corrupted = false;
    try {
        Solver(config).solve(p, calculator);
    } catch (const optimaru::ScoreMismatchError& error) {
        corrupted = true;
        std::printf("  ScoreMismatchError: %s\n", error.what());
    }
    check(!corrupted, "5,000 FULL_ASSERT steps: no score mismatch");
    check(p.score.hard == 0, "the plugin solve is feasible");
    const Score reported = p.score;
    check(sameScore(reported, scoreWith(everyConstraint(), p)),
          "the reported score == a fresh assembly's");
    std::printf("\n");
}

}  // namespace

int main() {
    verifyAssemblyParity();
    verifyIncremental();
    verifyRawCostsByHand();
    verifyCatalog();
    verifyOverrides();
    verifyBoxTypeCost();
    verifyFullAssertSolve();
    if (failures == 0) {
        std::printf("All box-sizing plugin checks passed.\n");
        return 0;
    }
    std::printf("%d box-sizing plugin check(s) FAILED.\n", failures);
    return 1;
}
