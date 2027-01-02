// Tests of the constraint components, the assembly (vrp/constraints.hpp) and its move previews.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/move/strategies/granular_local_search.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/testing/preview_parity.hpp"
#include "vrp/constraints.hpp"
#include "vrp/score/constraint/route_sums.hpp"
#include "vrp/model/demo_data.hpp"
#include "vrp/model/domain.hpp"
#include "vrp/model/nearby.hpp"
#include "vrp/score/calculation/score_calculator.hpp"
#include "vrp/solver.hpp"
#include "optimaru/testing/check.hpp"
#include "vrp_reference.hpp"

using namespace vrp;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

ConstraintAssembly copyOf(const std::string& name);  // below

Score scoreWith(DecomposedCalculator& calculator, VehicleRoutePlan& plan) {
    calculator.rebuild(plan);
    return fromEngineScore(calculator.score());
}

// Spreads the visits over the vehicles at random; a share `poolRate` becomes unassigned and another
// one is in no list at all.
void randomizeRoutes(VehicleRoutePlan& plan, std::mt19937_64& rng, double poolRate) {
    for (Vehicle& vehicle : plan.vehicles) vehicle.visitIndices.clear();
    plan.unassignedVisitIndices.clear();
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    for (int v = 0; v < static_cast<int>(plan.visits.size()); ++v) {
        const double roll = unit(rng);
        if (roll < poolRate) {
            plan.unassignedVisitIndices.push_back(v);
            continue;
        }
        if (roll < 2 * poolRate) continue;  // in no list at all
        plan.vehicles[rng() % plan.vehicles.size()].visitIndices.push_back(v);
    }
}

void verifyAssemblyParity() {
    std::printf("== (a) Default assembly == the reference ==\n");
    VehicleRoutePlan plan = buildRandomInstance(40, 5, /*seed=*/11);

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);

    std::mt19937_64 rng(99);
    int mismatches = 0;
    const int rounds = 300;
    for (int round = 0; round < rounds; ++round) {
        randomizeRoutes(plan, rng, /*poolRate=*/0.10);
        const Score plugin = scoreWith(calculator, plan);
        const Score expected = reference::score(plan);
        if (!(plugin == expected) && ++mismatches <= 3) {
            std::printf("  MISMATCH @round %d: plugin=%s reference=%s\n", round,
                        plugin.str().c_str(), expected.str().c_str());
        }
    }
    check(mismatches == 0, std::to_string(rounds) + " random route layouts score identically");
    std::printf("\n");
}

bool near(const std::vector<double>& got, const std::vector<double>& want) {
    if (got.size() != want.size()) return false;
    for (std::size_t i = 0; i < got.size(); ++i)
        if (std::fabs(got[i] - want[i]) > 1e-6 * std::max(1.0, std::fabs(want[i]))) return false;
    return true;
}

// Every constraint, one that is off by default at weight 1 so that a wrong preview or a stale cost
// shows.
ConstraintAssembly everyConstraint() {
    ConstraintAssembly assembly = defaultConstraints();
    for (const auto& row : defaultConstraints().info())
        if (!row.default_enabled) assembly.weight(row.name, 1.0);
    return assembly;
}

// A plan with an input for every constraint.
VehicleRoutePlan busyInstance() {
    VehicleRoutePlan plan = buildRandomInstance(40, 5, /*seed=*/11);
    std::mt19937_64 rng(29);
    for (Vehicle& vehicle : plan.vehicles) {
        vehicle.capacity = 12;
        vehicle.backhaulsLast = true;
        vehicle.maxStops = 6;
        vehicle.maxTravelTime = 2000;
        vehicle.maxRouteDuration = 4 * 3600;
        vehicle.maxEndTime = vehicle.departureTime + 5 * 3600;
        vehicle.maxRouteRadiusMeters = 5000;
        vehicle.minLoadRatio = 0.5;
        vehicle.fixedCost = 1000;
        vehicle.capacities = {12};
        // The second break waits for the first one to end, past its latest start.
        const Seconds start = vehicle.departureTime + 3600;
        vehicle.breaks = {Break{start, start + 600, 1800}, Break{start, start + 900, 600}};
    }
    plan.vehicles[0].profileVisitsIndex = 0;
    plan.profileVisits = {ProfileVisits{{1, 2, 3, 4}, {5, 6, 7, 8}}};
    for (std::size_t v = 0; v < plan.visits.size(); ++v) {
        Visit& visit = plan.visits[v];
        visit.demands = {1 + static_cast<int>(rng() % 4)};
        if (v < 15) visit.groupIndex = static_cast<int>(v / 3);
        if (v < 15 && v % 3 > 0) visit.afterVisitIndices = {static_cast<int>(v) - 1};
        visit.backhaul = v >= 30;
    }
    preparePlan(plan);
    plan.rebuildUnassignedPool();
    return plan;
}

// Random walk through the Editor: every cost == a fresh assembly's, every preview == the applied
// score.
void verifyIncremental() {
    std::printf("== (b) Every constraint: incremental == full recompute ==\n");
    VehicleRoutePlan plan = busyInstance();
    DecomposedCalculator calculator;
    everyConstraint().into(calculator);
    optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);

    using Descriptor = optimaru::SolutionTraits<VehicleRoutePlan>;
    std::mt19937_64 rng(3);
    int mismatches = 0;
    std::vector<int> nonZero(defaultConstraints().size(), 0);
    const int steps = 1500;
    for (int step = 0; step < steps; ++step) {
        const int list_count = Descriptor::list_count(plan);
        const int from = static_cast<int>(rng() % static_cast<std::uint64_t>(list_count));
        if (Descriptor::list_size(plan, from) == 0) continue;
        const int position = static_cast<int>(
                rng() % static_cast<std::uint64_t>(Descriptor::list_size(plan, from)));
        const int element = Descriptor::element_at(plan, from, position);
        editor.remove(from, position);

        const int to = static_cast<int>(rng() % static_cast<std::uint64_t>(list_count));
        const int insert_at = static_cast<int>(
                rng() % static_cast<std::uint64_t>(Descriptor::list_size(plan, to) + 1));
        editor.insert(to, insert_at, element);

        const Score incremental = fromEngineScore(editor.score());
        DecomposedCalculator fresh;
        everyConstraint().into(fresh);
        const Score full = scoreWith(fresh, plan);
        if (!(incremental == full) && ++mismatches <= 3) {
            std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                        incremental.str().c_str(), full.str().c_str());
        }
        const auto running = calculator.constraint_costs();
        const auto expected = fresh.constraint_costs();
        for (std::size_t c = 0; c < expected.size(); ++c) {
            if (!near(running[c].unit_costs, expected[c].unit_costs) && ++mismatches <= 3)
                std::printf("  COST MISMATCH @step %d: %s\n", step, expected[c].name.c_str());
            for (double cost : expected[c].unit_costs) {
                if (cost == 0.0) continue;
                ++nonZero[c];
                break;
            }
        }
    }
    check(mismatches == 0, std::to_string(steps) +
                                   " random list moves, the score and every cost == a fresh "
                                   "assembly's");
    const auto rows = defaultConstraints().info();
    for (std::size_t c = 0; c < rows.size(); ++c) {
        // A constraint that is off by default may need an input this plan does not have.
        check(nonZero[c] > 0 || !rows[c].default_enabled,
              rows[c].name + " is not zero in " + std::to_string(nonZero[c]) + " states");
    }
    const optimaru::testing::PreviewParity parity =
            optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/5, /*trials=*/2000);
    check(parity.all_equal(), "every preview equals the applied score");
    std::printf("\n");
}

void verifyDefaultWalk() {
    std::printf("== (b2) Default assembly: incremental == the reference ==\n");
    VehicleRoutePlan plan = buildRandomInstance(40, 5, /*seed=*/11);
    plan.rebuildUnassignedPool();

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);

    using Descriptor = optimaru::SolutionTraits<VehicleRoutePlan>;
    std::mt19937_64 rng(3);
    int mismatches = 0;
    const int steps = 1500;
    for (int step = 0; step < steps; ++step) {
        const int list_count = Descriptor::list_count(plan);
        const int from = static_cast<int>(rng() % static_cast<std::uint64_t>(list_count));
        if (Descriptor::list_size(plan, from) == 0) continue;
        const int position = static_cast<int>(
                rng() % static_cast<std::uint64_t>(Descriptor::list_size(plan, from)));
        const int element = Descriptor::element_at(plan, from, position);
        editor.remove(from, position);

        const int to = static_cast<int>(rng() % static_cast<std::uint64_t>(list_count));
        const int insert_at = static_cast<int>(
                rng() % static_cast<std::uint64_t>(Descriptor::list_size(plan, to) + 1));
        editor.insert(to, insert_at, element);

        const Score incremental = fromEngineScore(editor.score());
        const Score full = reference::score(plan);
        if (!(incremental == full)) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s reference=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0,
          std::to_string(steps) + " random list moves, incremental == the reference");
    std::printf("\n");
}

void verifyPartialAssemblies() {
    std::printf("== (c) Single-component assemblies ==\n");
    VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/21);
    std::mt19937_64 rng(5);
    randomizeRoutes(plan, rng, /*poolRate=*/0.15);
    const Score full = reference::score(plan);

    {
        DecomposedCalculator calculator;
        calculator.emplace<VehicleCapacityCost>();
        calculator.emplace<MaxEndTimeCost>();
        const Score score = scoreWith(calculator, plan);
        check(score.hard == full.hard && score.medium == 0 && score.soft == 0,
              "the two hard components alone reproduce the hard level");
    }
    {
        DecomposedCalculator calculator;
        calculator.emplace<UnassignedVisitsCost>();
        const Score score = scoreWith(calculator, plan);
        check(score.hard == 0 && score.medium == full.medium && score.soft == 0,
              "unassignedVisitsCost alone reproduces the medium level");
    }
    {
        DecomposedCalculator calculator;
        calculator.emplace<TravelTimeCost>();
        const Score score = scoreWith(calculator, plan);
        check(score.hard == 0 && score.medium == 0 && score.soft == full.soft,
              "travelTimeCost alone reproduces the soft level");
    }
    std::printf("\n");
}

void verifyOverrides() {
    std::printf("== (d) Weight / level overrides ==\n");
    VehicleRoutePlan plan = buildRandomInstance(30, 3, /*seed=*/31);
    std::mt19937_64 rng(7);
    randomizeRoutes(plan, rng, /*poolRate=*/0.05);

    DecomposedCalculator baseline;
    baseline.emplace<VehicleCapacityCost>();
    const Score base = scoreWith(baseline, plan);

    {
        DecomposedCalculator calculator;
        calculator.emplace<VehicleCapacityCost>(10.0);
        const Score score = scoreWith(calculator, plan);
        check(score.hard == 10 * base.hard, "vehicleCapacityCost re-weighted to 10");
    }
    {
        DecomposedCalculator calculator;
        auto component = std::make_unique<VehicleCapacityCost>();
        component->level = optimaru::Level::Soft;
        calculator.add(std::move(component));
        const Score score = scoreWith(calculator, plan);
        check(score.hard == 0 && score.medium == 0 && score.soft == base.hard,
              "vehicleCapacityCost demoted to soft");
    }
    std::printf("\n");
}

void verifyConstraintTotals() {
    std::printf("== (e) constraintTotals() explains the score ==\n");
    VehicleRoutePlan plan = buildRandomInstance(25, 4, /*seed=*/9);
    std::mt19937_64 rng(5);
    randomizeRoutes(plan, rng, /*poolRate=*/0.10);

    const std::size_t componentCount = defaultConstraints().size();
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(plan);
    const optimaru::Score score = calculator.score();

    // A medium total is in medium units: fold it as the calculator does.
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
    check(calculator.constraint_totals().size() == componentCount,
          "one total per assembled component");
    std::printf("\n");
}

void verifyFullAssertSolve() {
    std::printf("== (f) FULL_ASSERT plugin solve ==\n");
    VehicleRoutePlan plan = buildRandomInstance(25, 4, /*seed=*/9);
    plan.rebuildUnassignedPool();

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.step_limit = 1000;
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    config.ruin_recreate_unimproved_step_trigger = 200;
    config.ruin_recreate_polish_steps = 100;

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);

    bool corrupted = false;
    try {
        Solver solver(config);
        solver.solve(plan, calculator);
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  ScoreMismatchError: %s\n", e.what());
    }
    check(!corrupted, "FULL_ASSERT plugin solve without score corruption");
    if (!corrupted) {
        const Score recomputed = calculateScore(plan);
        check(plan.score == recomputed, "plugin-reported score == full recompute");
    }
    std::printf("\n");
}

// A global without the preview contract, which switches previews off.
struct PreviewlessGlobal final : VrpGlobalConstraint {
    PreviewlessGlobal() : VrpGlobalConstraint("previewless", 1.0, optimaru::Level::Soft) {}
    void reset(const VehicleRoutePlan&, const std::vector<std::vector<int>>&) override {}
    void on_unit_changed(const VehicleRoutePlan&, int, const std::vector<int>&) override {}
    double cost() const override { return 0.0; }
};

void verifyPreviews() {
    std::printf("== (g) Plugin previews == applied score ==\n");
    VehicleRoutePlan plan = buildRandomInstance(40, 5, /*seed=*/11);
    std::mt19937_64 rng(3);
    randomizeRoutes(plan, rng, /*poolRate=*/0.10);
    plan.rebuildUnassignedPool();

    {
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);
        const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                editor, calculator, /*seed=*/5, /*trials=*/3000);
        std::printf("    %d moves checked, %d previewed, %d declined\n", parity.checked,
                    parity.previewed, parity.declined);
        check(parity.all_equal() && parity.previewed > 1000 && parity.declined == 0,
              "default assembly: every preview served and equal to the applied score");
    }
    {
        // Every optional policy weighed in. Run 1: a fractional fixed cost, which no measure
        // answers. Run 2: a break on every vehicle, so the duration measures decline. Run 3: two
        // more measured instances than the context has places.
        for (int run = 0; run < 4; ++run) {
            DecomposedCalculator calculator;
            ConstraintAssembly assembly = defaultConstraints();
            assembly.weight("routeDurationCost", 0.01);
            if (run == 3) {
                assembly.add_instances(
                        std::move(copyOf("maxStopsCost").weight("maxStopsCost", 2.0)));
                assembly.add_instances(
                        std::move(copyOf("maxTravelTimeCost").weight("maxTravelTimeCost", 3.0)));
            }
            for (Vehicle& vehicle : plan.vehicles) {
                vehicle.maxStops = 6;
                vehicle.maxTravelTime = 3 * 3600;
                vehicle.maxRouteDuration = 5 * 3600;
                vehicle.fixedCost = run == 1 ? 999.5 : 1000;
                if (run == 2) {
                    vehicle.breaks = {Break{vehicle.departureTime + 3600,
                                            vehicle.departureTime + 4 * 3600, 1800}};
                }
            }
            assembly.into(calculator);
            optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);
            const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                    editor, calculator, /*seed=*/6 + run, /*trials=*/2000);
            static const char* const kRuns[] = {
                    "assembly with route policies", "route policies, a fixed cost with a fraction",
                    "route policies and breaks", "route policies, seven measured instances"};
            check(parity.all_equal() && parity.previewed > 500 && parity.declined == 0,
                  std::string(kRuns[run]) + ": every preview equal to the applied score");
            if (run == 3) {
                int unplaced = 0;
                for (const auto& c : calculator.unit_constraint_list()) {
                    unplaced += c->preview_term() < 0 && (c->name == "maxStopsCost" ||
                                                          c->name == "maxTravelTimeCost")
                                        ? 1
                                        : 0;
                }
                check(unplaced == 2, "past five measures, two instances answer on their own");
            }
            for (Vehicle& vehicle : plan.vehicles) {
                vehicle.maxStops = 0;
                vehicle.maxTravelTime = 0;
                vehicle.maxRouteDuration = 0;
                vehicle.fixedCost = 0;
                vehicle.breaks.clear();
            }
        }
    }
    {
        // Two profiles (every other vehicle on a slower, non-metric matrix), routes that end at
        // another vehicle's depot, and the distance objective.
        VehicleRoutePlan profiled = plan;
        std::mt19937_64 matrixRng(9);
        Matrix seconds = profiled.durationMatrices.front();
        Matrix meters = profiled.distanceMatrices.front();
        for (auto& row : seconds)
            for (Seconds& cell : row) cell = cell * 2 + static_cast<Seconds>(matrixRng() % 300);
        for (auto& row : meters)
            for (Meters& cell : row) cell = cell + static_cast<Meters>(matrixRng() % 500);
        profiled.durationMatrices.push_back(std::move(seconds));
        profiled.distanceMatrices.push_back(std::move(meters));
        const std::size_t count = profiled.vehicles.size();
        for (std::size_t v = 0; v < count; ++v) {
            if (v % 2 == 0) profiled.vehicles[v].profileIndex = 1;
            profiled.vehicles[v].unitDistanceCost = static_cast<double>(v % 3);
            if (v % 3 == 0)
                profiled.vehicles[v].endLocationIndex =
                        profiled.vehicles[(v + 1) % count].startLocationIndex;
        }
        DecomposedCalculator calculator;
        defaultConstraints().weight("travelDistanceCost", 1).into(calculator);
        optimaru::Editor<VehicleRoutePlan> editor(profiled, calculator);
        const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                editor, calculator, /*seed=*/12, /*trials=*/3000);
        std::printf("    two profiles: %d moves checked, %d previewed, %d declined\n",
                    parity.checked, parity.previewed, parity.declined);
        check(parity.all_equal() && parity.previewed > 1000 && parity.declined == 0,
              "two profiles and end depots: every preview equal to the applied score");
    }
    {
        // Time-window segments: one window per visit, opening at random after departure and closing
        // soon after, tight vehicle end times, staggered departures, round trips and a second
        // profile.
        VehicleRoutePlan timed = plan;
        std::mt19937_64 windowRng(17);
        for (Visit& visit : timed.visits) {
            visit.minStartTime = hourMinute(8, 0) + static_cast<Seconds>(windowRng() % (6 * 3600));
            visit.maxEndTime = visit.minStartTime + visit.serviceDuration +
                               static_cast<Seconds>(windowRng() % 7200);
        }
        Matrix slower = timed.durationMatrices.front();
        for (auto& row : slower)
            for (Seconds& cell : row) cell = cell * 3 / 2 + static_cast<Seconds>(windowRng() % 600);
        timed.durationMatrices.push_back(std::move(slower));
        timed.distanceMatrices.push_back(timed.distanceMatrices.front());
        for (std::size_t v = 0; v < timed.vehicles.size(); ++v) {
            Vehicle& vehicle = timed.vehicles[v];
            vehicle.departureTime = hourMinute(7, 0) + static_cast<Seconds>(900 * v);
            vehicle.maxEndTime = hourMinute(15, 0);
            if (v % 2 == 1) vehicle.endLocationIndex = vehicle.startLocationIndex;
            if (v % 3 == 0) vehicle.profileIndex = 1;
        }
        timed.oneWindowEach = true;
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        optimaru::Editor<VehicleRoutePlan> editor(timed, calculator, optimaru::ScoreChecks::Full);
        const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                editor, calculator, /*seed=*/17, /*trials=*/4000);
        std::printf("    time-window segments: %d moves checked, %d previewed, %d declined\n",
                    parity.checked, parity.previewed, parity.declined);
        check(parity.all_equal() && parity.previewed > 1000 && parity.declined == 0,
              "time-window segments: every preview equal to the applied score");
        check(calculator.score().hard < 0, "time-window segments: the routes are late");

        // Lateness curves on the same plan: squares (soft), a fixed charge per late visit (hard),
        // cubes and an exponential. Run 1: a fifth curve, past LateCurves::kMax, walks the
        // written-out route. Run 2: visit groups, so that a preview uses the candidate slots, and a
        // hard curve whose sums leave the exact range. Run 3: every window opens at midnight, so
        // nothing waits. Run 4: several windows on a visit, so nothing is timed from segments.
        for (const int run : {0, 1, 2, 3, 4}) {
            const bool fifth = run == 1;
            const bool grouped = run == 2;
            VehicleRoutePlan curvedPlan = timed;
            if (grouped) {
                for (std::size_t v = 0; v < 24; ++v)
                    curvedPlan.visits[v].groupIndex = static_cast<int>(v / 4);
            }
            if (run == 3) {
                for (Visit& visit : curvedPlan.visits) visit.minStartTime = 0;
            }
            if (run == 4) curvedPlan.oneWindowEach = false;
            ConstraintAssembly curved = defaultConstraints();
            if (run == 0) {
                // At weight 0 it takes no curve slot, so the four below are all previewed from the
                // sums.
                curved.emplace<LateCurveCost>(
                        "switchedOffCurve", [](std::int64_t m) { return m; }, 0.0,
                        optimaru::Level::Soft);
            }
            curved.emplace<LateCurveCost>(
                    "squaredLateCost", [](std::int64_t m) { return m * m; }, 1.0,
                    optimaru::Level::Soft);
            curved.emplace<LateCurveCost>(
                    "lateVisitCount", [](std::int64_t m) -> std::int64_t { return m > 0 ? 1 : 0; },
                    30.0, optimaru::Level::Hard);
            curved.emplace<LateCurveCost>(
                    "cubedLateCost", [](std::int64_t m) { return m * m * m; }, 0.001,
                    optimaru::Level::Soft);
            if (!grouped) {
                // Capped so that it stays in range.
                curved.emplace<LateCurveCost>(
                        "expLateCost",
                        [](std::int64_t m) -> std::int64_t {
                            const double capped =
                                    static_cast<double>(std::min<std::int64_t>(m, 600));
                            return std::llround(100.0 * (std::exp(capped / 60.0) - 1.0));
                        },
                        0.01, optimaru::Level::Soft);
            } else {
                // In its place: one late visit costs 2^47 at weight 64, past the exact range.
                curved.emplace<LateCurveCost>(
                        "hugeLateCharge", [](std::int64_t) { return std::int64_t{1} << 47; }, 64.0,
                        optimaru::Level::Hard);
            }
            if (fifth) {
                curved.emplace<LateCurveCost>(
                        "lateOverAnHour",
                        [](std::int64_t m) -> std::int64_t { return m > 60 ? m - 60 : 0; }, 2.0,
                        optimaru::Level::Soft);
            }
            DecomposedCalculator curvedCalculator;
            curved.into(curvedCalculator);
            optimaru::Editor<VehicleRoutePlan> curvedEditor(curvedPlan, curvedCalculator,
                                                            optimaru::ScoreChecks::Full);
            const optimaru::testing::PreviewParity curvedParity =
                    optimaru::testing::run_preview_parity(curvedEditor, curvedCalculator,
                                                          /*seed=*/18, /*trials=*/4000);
            const char* const label[] = {"four", "five", "groups and a huge charge", "no waiting",
                                         "not timed"};
            std::printf("    lateness curves (%s): %d moves checked, %d previewed, %d declined\n",
                        label[run], curvedParity.checked, curvedParity.previewed,
                        curvedParity.declined);
            check(curvedParity.all_equal() && curvedParity.previewed > 1000 &&
                          curvedParity.declined == 0,
                  run == 0   ? "four lateness curves: every preview equal to the applied score"
                  : run == 1 ? "five lateness curves: every preview equal to the applied score"
                  : run == 2 ? "lateness curves with groups and a charge past the exact range: "
                               "every preview equal to the applied score"
                  : run == 3 ? "lateness curves on a plan without waiting: every preview equal "
                               "to the applied score"
                             : "lateness curves on a plan not timed from segments: every preview "
                               "equal to the applied score");
            std::int64_t squares = 0;
            for (std::size_t v = 0; v < curvedPlan.vehicles.size(); ++v) {
                detail::walkRoute(
                        curvedPlan, static_cast<int>(v), curvedPlan.vehicles[v].visitIndices,
                        [&](int visitIndex, Seconds arrival) {
                            const Seconds over = curvedPlan.visits[visitIndex].overrun(arrival);
                            const std::int64_t m = over > 0 ? (over + 59) / 60 : 0;
                            squares += m * m;
                        });
            }
            double squaredTotal = -1.0;
            for (const auto& total : curvedCalculator.constraint_totals())
                if (total.name == "squaredLateCost") squaredTotal = total.cost;
            check(squares > 0 && squaredTotal == static_cast<double>(squares),
                  "lateness curves: squaredLateCost is the sum of squared late minutes");
        }
    }
    {
        // Profile visits: three entries, one vehicle without, forbidden and preferred visits spread
        // over the routes.
        VehicleRoutePlan listed = plan;
        listed.profileVisits = {{{1, 4, 9, 16, 25}, {2, 3}}, {{3, 7}, {1, 10, 20, 30}}, {{}, {5}}};
        for (std::size_t v = 0; v < listed.vehicles.size(); ++v)
            listed.vehicles[v].profileVisitsIndex = static_cast<int>(v % 4) - 1;
        checkProfileVisits(listed);
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        optimaru::Editor<VehicleRoutePlan> editor(listed, calculator, optimaru::ScoreChecks::Full);
        const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                editor, calculator, /*seed=*/14, /*trials=*/3000);
        std::printf("    with profile visits: %d moves checked, %d previewed, %d declined\n",
                    parity.checked, parity.previewed, parity.declined);
        check(parity.all_equal() && parity.previewed > 1000 && parity.declined == 0,
              "assembly with profile visits: every preview equal to the applied score");

        // The solve keeps every forbidden visit off its vehicle.
        VehicleRoutePlan solved = listed;
        Solver::Config config;
        config.step_limit = 3000;
        config.time_limit = std::chrono::seconds(60);
        config.seed = 4;
        config.score_checks = optimaru::ScoreChecks::Full;
        bool corrupted = false;
        try {
            Solver(config).solve(solved);
        } catch (const optimaru::ScoreMismatchError& error) {
            corrupted = true;
            std::printf("    %s\n", error.what());
        }
        int served = 0;
        for (std::size_t v = 0; v < solved.vehicles.size(); ++v) {
            for (int visit : solved.vehicles[v].visitIndices)
                served += solved.forbids(static_cast<int>(v), visit) ? 1 : 0;
        }
        check(!corrupted && served == 0,
              "a FULL_ASSERT solve with profile visits serves no visit on a vehicle that "
              "forbids it");
    }
    {
        // Visit groups with an order inside them.
        for (std::size_t v = 0; v < 24; ++v) {
            plan.visits[v].groupIndex = static_cast<int>(v / 4);
            if (v % 4 != 0) plan.visits[v].afterVisitIndices = {static_cast<int>(v) - 1};
        }
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);
        const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                editor, calculator, /*seed=*/8, /*trials=*/3000);
        std::printf("    with groups: %d moves checked, %d previewed, %d declined\n",
                    parity.checked, parity.previewed, parity.declined);
        check(parity.all_equal() && parity.previewed > 1000 && parity.declined == 0,
              "assembly with visit groups and an order: every preview equal to the applied score");
        for (Visit& visit : plan.visits) {
            visit.groupIndex = -1;
            visit.afterVisitIndices.clear();
        }
    }
    {
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        calculator.emplace<PreviewlessGlobal>();
        optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);
        const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                editor, calculator, /*seed=*/7, /*trials=*/300);
        check(parity.previewed == 0 && parity.declined > 0,
              "a global without the preview contract switches previews off");
    }
    std::printf("\n");
}

// The components answer from the shared sums for a candidate route of forward, reversed, unassigned
// and detached pieces, and agree with cost() on the same route written out. Lateness declines
// exactly when the sums cannot settle it.
void verifyPiecewiseByHand() {
    std::printf("== (i) Piecewise previews by hand ==\n");
    VehicleRoutePlan plan = buildRandomInstance(12, 2, /*seed=*/21);
    for (Visit& visit : plan.visits) {
        visit.minStartTime = 0;  // no waiting: the sums settle finish times
        visit.maxEndTime = 48 * 3600;
    }
    plan.vehicles[0].visitIndices = {0, 1, 2, 3, 4};
    plan.vehicles[1].visitIndices = {5, 6, 7, 8};
    plan.vehicles[1].endLocationIndex = plan.vehicles[1].startLocationIndex;
    plan.unassignedVisitIndices = {9, 10};
    // 11 is in no list at all, like the element a repair inserts.
    const int pool = static_cast<int>(plan.vehicles.size());

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(plan);

    // Vehicle 0 would hold its own [0,2) forward, vehicle 1's [1,4) reversed, unassigned visit 9,
    // the detached visit 11, then its own [3,5).
    const optimaru::ListPiece pieces[] = {{0, 0, 2, false},
                                          {1, 1, 4, true},
                                          {pool, 0, 1, false},
                                          {-1, 11, 12, false},
                                          {0, 3, 5, false}};
    const std::vector<int> written = {0, 1, 8, 7, 6, 9, 11, 3, 4};
    const auto& constraints = calculator.unit_constraint_list();
    int compared = 0;
    for (const auto& c : constraints) {
        if (!c->supports_piecewise_preview()) continue;
        double piecewise = -1.0;
        const bool answered = c->piecewise_cost(plan, 0, pieces, 5, piecewise);
        if (!answered) continue;
        const double walked = c->cost(plan, 0, written);
        check(piecewise == walked,
              c->name + ": piecewise answer equals cost() of the written-out route");
        ++compared;
    }
    // The three summed components, the four that cost nothing without an order, backhauls or
    // profile visits, the six vehicle limits (none set), vehicleFixedCost and routeDurationCost.
    check(compared >= 15,
          "the three summed unit components, visitOrderCost, backhaulOrderCost, the two profile "
          "visit components, vehicleMaxEndTimeCost, the five limits, vehicleFixedCost and "
          "routeDurationCost compared");
    {
        // Limits on vehicle 0 tight enough that each charges the candidate route.
        VehicleRoutePlan limited = plan;
        Vehicle& vehicle = limited.vehicles[0];
        vehicle.maxStops = 4;
        vehicle.maxTravelTime = 60;
        vehicle.maxRouteDuration = 120;
        vehicle.fixedCost = 25.0;
        DecomposedCalculator limits;
        addDefaultConstraints(limits);
        limits.rebuild(limited);
        int charged = 0;
        for (const auto& c : limits.unit_constraint_list()) {
            if (!c->supports_piecewise_preview()) continue;
            double piecewise = -1.0;
            const bool answered = c->piecewise_cost(limited, 0, pieces, 5, piecewise);
            const double walked = c->cost(limited, 0, written);
            if (!answered) continue;
            check(piecewise == walked,
                  c->name +
                          " with the limits set: piecewise answer equals cost() of the "
                          "written-out route");
            charged += walked > 0.0 ? 1 : 0;
        }
        // maxStops, maxTravelTime, maxRouteDuration, fixed cost, travel and routeDuration (answered
        // even at weight 0).
        check(charged >= 6, "the measured limits charge the candidate route");
    }
    // The unassigned list costs 0 from pieces too.
    for (const auto& c : constraints) {
        if (!c->supports_piecewise_preview()) continue;
        double piecewise = -1.0;
        check(!c->piecewise_cost(plan, pool, pieces, 5, piecewise) || piecewise == 0.0,
              c->name + ": the pool costs nothing");
    }
    // visitGroupCost is 0 without groups; unassignedVisitsCost is the unassigned penalty with
    // vehicle 0 holding the pieces.
    for (const auto& g : calculator.global_constraint_list()) {
        if (!g->supports_piecewise_preview()) continue;
        std::vector<int> members1 = plan.vehicles[1].visitIndices;
        const optimaru::PreviewedUnit changes[1] = {{0, &written, pieces, 5}};
        double piecewise = -1.0;
        const bool answered = g->piecewise_preview_cost(plan, changes, 1, piecewise);
        if (g->name == "visitGroupCost") {
            check(answered && piecewise == 0.0,
                  g->name + ": a plan without groups answers 0 from pieces");
        }
        if (g->name != "unassignedVisitsCost") continue;
        std::int64_t expected = 0;
        for (const Visit& visit : plan.visits) expected += visit.unassignedPenalty();
        for (int v : written)
            expected -= plan.visits[static_cast<std::size_t>(v)].unassignedPenalty();
        for (int v : members1)
            expected -= plan.visits[static_cast<std::size_t>(v)].unassignedPenalty();
        check(answered && piecewise == static_cast<double>(expected),
              g->name + ": piecewise answer equals the hand-counted unrouted penalty");
    }

    // Without oneWindowEach a deadline the route cannot meet is declined; cost() on the written-out
    // route reports the minutes.
    {
        plan.visits[4].maxEndTime = 60;  // a minute after departure
        calculator.rebuild(plan);
        for (const auto& c : constraints) {
            if (c->name != "maxEndTimeCost") continue;
            double piecewise = -1.0;
            check(!c->piecewise_cost(plan, 0, pieces, 5, piecewise),
                  "lateness declines when the route may run late");
            check(c->cost(plan, 0, written) > 0.0, "... and cost() reports the lateness");
        }
        plan.visits[4].maxEndTime = 48 * 3600;
    }
    {
        plan.visits[6].minStartTime = plan.vehicles[0].departureTime + 3600;  // waiting
        calculator.rebuild(plan);
        for (const auto& c : constraints) {
            if (c->name != "maxEndTimeCost") continue;
            double piecewise = -1.0;
            check(!c->piecewise_cost(plan, 0, pieces, 5, piecewise),
                  "lateness declines on a plan with waiting");
        }
        plan.visits[6].minStartTime = 0;
    }

    // With oneWindowEach the segments answer late and waiting candidate routes exactly, for every
    // kind of piece.
    {
        plan.oneWindowEach = true;
        plan.vehicles[0].maxEndTime = plan.vehicles[0].departureTime + 2 * 3600;
        plan.visits[4].maxEndTime = 60;                                     // late
        plan.visits[7].maxEndTime = plan.vehicles[0].departureTime + 1800;  // late, reversed piece
        plan.visits[6].minStartTime = plan.vehicles[0].departureTime + 3600;  // waiting
        calculator.rebuild(plan);
        int timed = 0;
        for (const auto& c : constraints) {
            if (c->name != "maxEndTimeCost" && c->name != "vehicleMaxEndTimeCost") continue;
            double piecewise = -1.0;
            const bool answered = c->piecewise_cost(plan, 0, pieces, 5, piecewise);
            const double walked = c->cost(plan, 0, written);
            check(answered && piecewise == walked && walked > 0.0,
                  c->name + ": time-window segments answer the late, waiting route exactly");
            ++timed;
        }
        check(timed == 2, "both time components compared");

        // Visit 11 delays vehicle 0's own [0,5), whose first visit is then late, until the wait at
        // visit 2 absorbs the delay. From visit 3 on the arrivals are the list's own, so the late
        // minutes of visit 4 come from its prefix sums.
        plan.vehicles[0].maxEndTime = 0;
        plan.visits[7].maxEndTime = 48 * 3600;
        plan.visits[6].minStartTime = 0;
        plan.visits[0].maxEndTime = plan.vehicles[0].departureTime + 60;
        plan.visits[2].minStartTime = plan.vehicles[0].departureTime + 6 * 3600;
        plan.visits[4].maxEndTime = plan.vehicles[0].departureTime + 6 * 3600 + 60;
        calculator.rebuild(plan);
        const optimaru::ListPiece rejoin[] = {{-1, 11, 12, false}, {0, 0, 5, false}};
        const std::vector<int> rejoinWritten = {11, 0, 1, 2, 3, 4};
        for (const auto& c : constraints) {
            if (c->name != "maxEndTimeCost") continue;
            double piecewise = -1.0;
            const bool answered = c->piecewise_cost(plan, 0, rejoin, 2, piecewise);
            const double walked = c->cost(plan, 0, rejoinWritten);
            const double own = c->cost(plan, 0, plan.vehicles[0].visitIndices);
            check(answered && piecewise == walked && walked > own && own > 0.0,
                  "a late piece that rejoins its own schedule is answered exactly");
        }
        plan.visits[0].maxEndTime = 48 * 3600;
        plan.visits[2].minStartTime = 0;
        plan.oneWindowEach = false;
        plan.vehicles[0].maxEndTime = 0;
        plan.visits[4].maxEndTime = 48 * 3600;
        plan.visits[7].maxEndTime = 48 * 3600;
        plan.visits[6].minStartTime = 0;
        calculator.rebuild(plan);
    }

    // With the global as the only summed component, its reset() has to prepare the shared sums.
    {
        VehicleRoutePlan wide = buildRandomInstance(40, 5, /*seed=*/12);
        std::mt19937_64 rng(4);
        randomizeRoutes(wide, rng, /*poolRate=*/0.10);
        wide.rebuildUnassignedPool();
        DecomposedCalculator onlyGlobal;
        defaultConstraints().only({"unassignedVisitsCost", "maxStopsCost"}).into(onlyGlobal);
        optimaru::Editor<VehicleRoutePlan> editor(wide, onlyGlobal);
        const optimaru::testing::PreviewParity parity =
                optimaru::testing::run_preview_parity(editor, onlyGlobal, /*seed=*/8, 1500);
        check(parity.all_equal() && parity.declined == 0 && parity.previewed > 500,
              "global-only summed assembly: every preview equals the applied score");
    }
    std::printf("\n");
}

void verifyTimeLimitOnPluginPath() {
    std::printf("== (h) Time limit on the plugin path ==\n");
    VehicleRoutePlan plan = buildRandomInstance(800, 40, /*seed=*/7);
    plan.rebuildUnassignedPool();

    Solver::Config config;
    config.time_limit = std::chrono::seconds(1);
    config.seed = 1;
    // Timed from the first best, which is the construction's result: the construction does not read
    // the clock.
    auto started = std::chrono::steady_clock::now();
    bool constructed = false;
    config.on_new_best = [&](std::int64_t, const Score&) {
        if (!constructed) {
            constructed = true;
            started = std::chrono::steady_clock::now();
        }
    };

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    Solver(config).solve(plan, calculator);
    const double seconds =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    std::printf("    1 s limit, 800 visits: local search took %.2f s\n", seconds);
    // Generous, for a loaded CI runner.
    check(seconds < 2.5, "a 1 s plugin-path solve ends within 2.5 s");
    std::printf("\n");
}

// Raw costs by hand. Four visits, two vehicles, 100 s of driving per index step (location k at
// longitude 0.001 * k on the equator, home = location 0). Visit k is at location k + 1 with demand
// 3, 60 s of service, window [0, 24 h] and an automatic penalty of 1 minute. Vehicles of capacity
// 10 leave at 0 on open routes. With vehicle 0 on visits 0 1 2 3 the arrivals are 100, 260, 420,
// 580; the route ends at 640 and drives 400 s.
VehicleRoutePlan buildHandInstance() {
    VehicleRoutePlan plan;
    plan.name = "hand";
    for (int k = 0; k < 5; ++k) plan.locations.push_back(Location{0.0, 0.001 * k, k});
    for (int v = 0; v < 2; ++v) {
        Vehicle vehicle;
        vehicle.id = std::to_string(v);
        vehicle.capacity = 10;
        vehicle.startLocationIndex = 0;
        vehicle.departureTime = 0;
        plan.vehicles.push_back(vehicle);
    }
    for (int k = 0; k < 4; ++k) {
        Visit visit;
        visit.id = "v" + std::to_string(k);
        visit.name = visit.id;
        visit.locationIndex = k + 1;
        visit.demand = 3;
        visit.minStartTime = 0;
        visit.maxEndTime = 24 * 3600;
        visit.serviceDuration = 60;
        plan.visits.push_back(visit);
    }
    Matrix seconds(5, std::vector<Seconds>(5, 0));
    for (int a = 0; a < 5; ++a)
        for (int b = 0; b < 5; ++b) seconds[a][b] = 100 * std::abs(a - b);
    plan.durationMatrices = {seconds};
    plan.distanceMatrices = {seconds};
    return plan;
}

// Vehicle 0 serves visits 0 1 2 3; the rest is empty.
VehicleRoutePlan handRouted() {
    VehicleRoutePlan plan = buildHandInstance();
    plan.vehicles[0].visitIndices = {0, 1, 2, 3};
    return plan;
}

// The raw costs of one constraint of the default assembly: vehicle 0, vehicle 1, unassigned list;
// one entry for a global.
std::vector<double> rawCosts(VehicleRoutePlan plan, const std::string& name) {
    plan.rebuildUnassignedPool();
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(plan);
    calculator.score();
    for (const auto& entry : calculator.constraint_costs())
        if (entry.name == name) return entry.unit_costs;
    throw std::logic_error("no constraint " + name);
}

void byHand(const std::string& name, const std::function<void(VehicleRoutePlan&)>& positive,
            const std::vector<double>& positiveCosts,
            const std::function<void(VehicleRoutePlan&)>& zero,
            const std::vector<double>& zeroCosts) {
    VehicleRoutePlan up = handRouted();
    positive(up);
    check(near(rawCosts(up, name), positiveCosts), name + " positive");
    VehicleRoutePlan down = handRouted();
    zero(down);
    check(near(rawCosts(down, name), zeroCosts), name + " zero");
}

void verifyRawCostsByHand() {
    std::printf("== (j) Raw costs by hand ==\n");
    constexpr double pi = 3.14159265358979323846;
    // On the equator the haversine distance is R * dLongitude (radians), and the projection keeps
    // the visits on one line.
    const double meterPerStep = 6371000.0 * 0.001 * pi / 180.0;
    const std::vector<double> none{0.0, 0.0, 0.0};
    const auto keep = [](VehicleRoutePlan&) {};
    const auto park = [](VehicleRoutePlan& p) { p.vehicles[0].visitIndices.clear(); };

    // Demand 4 x 3 = 12 on capacity 10 -> 2.
    byHand(
            "vehicleCapacityCost", keep, {2.0, 0.0, 0.0},
            [](VehicleRoutePlan& p) { p.vehicles[0].capacity = 12; }, none);
    // Visit 2 finishes at 480 against 400 (80 s -> 2 min), visit 3 at 640
    // against 580 (60 s -> 1 min).
    byHand(
            "maxEndTimeCost",
            [](VehicleRoutePlan& p) {
                p.visits[2].maxEndTime = 400;
                p.visits[3].maxEndTime = 580;
            },
            {3.0, 0.0, 0.0}, [](VehicleRoutePlan& p) { p.visits[3].maxEndTime = 640; }, none);
    // 4 legs of 100 s, open; an end depot at home adds visit 3 -> home = 400 s.
    byHand("travelTimeCost", keep, {400.0, 0.0, 0.0}, park, none);
    byHand(
            "travelTimeCost",
            [](VehicleRoutePlan& p) {
                p.vehicles[0].endLocationIndex = p.vehicles[0].startLocationIndex;
            },
            {800.0, 0.0, 0.0},
            [](VehicleRoutePlan& p) {
                p.vehicles[0].endLocationIndex = p.vehicles[0].startLocationIndex;
                p.vehicles[0].visitIndices.clear();  // a parked vehicle drives 0
            },
            none);
    // The same 4 legs of 100 m, times Vehicle::unitDistanceCost.
    byHand("travelDistanceCost", keep, {400.0, 0.0, 0.0}, park, none);
    byHand(
            "travelDistanceCost", [](VehicleRoutePlan& p) { p.vehicles[0].unitDistanceCost = 2.5; },
            {1000.0, 0.0, 0.0},
            [](VehicleRoutePlan& p) {
                p.vehicles[0].unitDistanceCost = 0.0;   // a vehicle whose meters cost nothing
                p.vehicles[1].unitDistanceCost = 50.0;  // and an idle one, which drives nothing
            },
            none);
    byHand(
            "maxTravelTimeCost", [](VehicleRoutePlan& p) { p.vehicles[0].maxTravelTime = 300; },
            {100.0, 0.0, 0.0}, [](VehicleRoutePlan& p) { p.vehicles[0].maxTravelTime = 400; },
            none);
    byHand(
            "maxRouteDurationCost",
            [](VehicleRoutePlan& p) { p.vehicles[0].maxRouteDuration = 600; }, {40.0, 0.0, 0.0},
            [](VehicleRoutePlan& p) { p.vehicles[0].maxRouteDuration = 640; }, none);
    byHand(
            "vehicleMaxEndTimeCost", [](VehicleRoutePlan& p) { p.vehicles[0].maxEndTime = 600; },
            {40.0, 0.0, 0.0}, [](VehicleRoutePlan& p) { p.vehicles[0].maxEndTime = 640; }, none);
    byHand(
            "maxStopsCost", [](VehicleRoutePlan& p) { p.vehicles[0].maxStops = 3; },
            {1.0, 0.0, 0.0}, [](VehicleRoutePlan& p) { p.vehicles[0].maxStops = 4; }, none);
    // The farthest visit (3, at location 4) is 4 steps from home.
    byHand(
            "maxRouteRadiusCost",
            [&](VehicleRoutePlan& p) {
                p.vehicles[0].maxRouteRadiusMeters = 4 * meterPerStep - 25.0;
            },
            {25.0, 0.0, 0.0},
            [&](VehicleRoutePlan& p) {
                p.vehicles[0].maxRouteRadiusMeters = 4 * meterPerStep + 1.0;
            },
            none);
    // Four visits on one line, 3 steps from the first to the last: radius 1.5.
    byHand(
            "enclosingCircleRadiusCost", keep, {1.5 * meterPerStep, 0.0, 0.0},
            [](VehicleRoutePlan& p) { p.vehicles[0].visitIndices = {0}; }, none);
    // Target 16 * 1.0 against 12 delivered; 16 * 0.75 = 12 is exactly met.
    byHand(
            "minCapacityUtilizationCost",
            [](VehicleRoutePlan& p) {
                p.vehicles[0].capacity = 16;
                p.vehicles[0].minLoadRatio = 1.0;
            },
            {4.0, 0.0, 0.0},
            [](VehicleRoutePlan& p) {
                p.vehicles[0].capacity = 16;
                p.vehicles[0].minLoadRatio = 0.75;
            },
            none);
    byHand("routeDurationCost", keep, {640.0, 0.0, 0.0}, park, none);
    // 100 + 260 + 420 + 580.
    byHand("latencyCost", keep, {1360.0, 0.0, 0.0}, park, none);
    // Extra dimensions: demands (2, 30) x 4 against capacities (5, 100): 3 + 20.
    const auto dimensions = [](VehicleRoutePlan& p) {
        for (Vehicle& vehicle : p.vehicles) vehicle.capacities = {5, 100};
        for (Visit& visit : p.visits) visit.demands = {2, 30};
    };
    byHand(
            "vehicleCapacitiesCost", dimensions, {23.0, 0.0, 0.0},
            [&dimensions](VehicleRoutePlan& p) {
                dimensions(p);
                for (Vehicle& vehicle : p.vehicles) vehicle.capacities = {8, 120};
            },
            none);
    // A visit that lists one demand of two dimensions carries 0 in the second.
    byHand(
            "vehicleCapacitiesCost",
            [](VehicleRoutePlan& p) {
                for (Vehicle& vehicle : p.vehicles) vehicle.capacities = {1, 0};
                p.visits[0].demands = {3};
            },
            {2.0, 0.0, 0.0},
            [](VehicleRoutePlan& p) {
                for (Vehicle& vehicle : p.vehicles) vehicle.capacities = {3, 0};
                p.visits[0].demands = {3};
            },
            none);
    // A break of [0, 100] on a vehicle that leaves at 200 starts at 200: 100 s late, 2 minutes. On
    // time with latestStart 200.
    byHand(
            "vehicleBreakCost",
            [](VehicleRoutePlan& p) {
                p.vehicles[0].departureTime = 200;
                p.vehicles[0].breaks = {Break{0, 100, 30}};
            },
            {2.0, 0.0, 0.0},
            [](VehicleRoutePlan& p) {
                p.vehicles[0].departureTime = 200;
                p.vehicles[0].breaks = {Break{0, 200, 30}};
            },
            none);
    // Visit 2 (arrival 420, 60 s of service) meets neither [0, 300] nor [350, 400]: 80 s past the
    // last, 2 minutes. With [500, 1000] as the second window it waits: on time.
    byHand(
            "maxEndTimeCost",
            [](VehicleRoutePlan& p) { p.visits[2].timeWindows = {{0, 300}, {350, 400}}; },
            {2.0, 0.0, 0.0},
            [](VehicleRoutePlan& p) { p.visits[2].timeWindows = {{0, 300}, {500, 1000}}; }, none);
    byHand(
            "vehicleFixedCost", [](VehicleRoutePlan& p) { p.vehicles[0].fixedCost = 50.0; },
            {50.0, 0.0, 0.0},
            [](VehicleRoutePlan& p) { p.vehicles[1].fixedCost = 50.0; },  // vehicle 1 stays unused
            none);
    // Visits 2 and 3 unassigned: 1 automatic minute + 90 explicit ones.
    byHand("unassignedVisitsCost",
           [](VehicleRoutePlan& p) {
               p.vehicles[0].visitIndices = {0, 1};
               p.visits[3].unassignedPenaltyMinutes = 90;
           },
           {91.0}, keep, {0.0});
    // Visits 0, 1 and 2 are one group; visit 2 on vehicle 1 is apart from the other two.
    const auto grouped = [](VehicleRoutePlan& p) {
        for (int v : {0, 1, 2}) p.visits[static_cast<std::size_t>(v)].groupIndex = 4;
    };
    byHand("visitGroupCost",
           [&grouped](VehicleRoutePlan& p) {
               grouped(p);
               p.vehicles[0].visitIndices = {0, 1, 3};
               p.vehicles[1].visitIndices = {2};
           },
           {1.0}, grouped, {0.0});
    // Two of the group on a route and one unassigned: one apart. Over two vehicles and the
    // unassigned list: two apart.
    byHand(
            "visitGroupCost",
            [&grouped](VehicleRoutePlan& p) {
                grouped(p);
                p.vehicles[0].visitIndices = {0, 1, 3};
            },
            {1.0},
            [&grouped](VehicleRoutePlan& p) {
                grouped(p);
                p.vehicles[0].visitIndices = {3};  // the three wait together
            },
            {0.0});
    byHand("visitGroupCost",
           [&grouped](VehicleRoutePlan& p) {
               grouped(p);
               p.vehicles[0].visitIndices = {0, 3};
               p.vehicles[1].visitIndices = {1};
           },
           {2.0}, grouped, {0.0});
    // Visit 0 comes after visits 1 and 2. The route 0 1 2 3 has two pairs in the wrong order, 1 2 0
    // 3 none. With visit 2 on the other vehicle only the pair (1, 0) counts.
    const auto ordered = [&grouped](VehicleRoutePlan& p) {
        grouped(p);
        p.visits[0].afterVisitIndices = {1, 2};
    };
    byHand(
            "visitOrderCost", ordered, {2.0, 0.0, 0.0},
            [&ordered](VehicleRoutePlan& p) {
                ordered(p);
                p.vehicles[0].visitIndices = {1, 2, 0, 3};
            },
            none);
    byHand(
            "visitOrderCost",
            [&ordered](VehicleRoutePlan& p) {
                ordered(p);
                p.vehicles[0].visitIndices = {0, 1, 3};
                p.vehicles[1].visitIndices = {2};
            },
            {1.0, 0.0, 0.0},
            [&ordered](VehicleRoutePlan& p) {
                ordered(p);
                p.vehicles[0].visitIndices = {3};  // the group waits: no order to keep
            },
            none);
    std::printf("\n");
}

void verifyCatalog() {
    std::printf("== (k) Catalog ==\n");
    using optimaru::Level;
    struct Row {
        const char* name;
        Level level;
        double weight;
        bool global = false;
    };
    const Row expected[] = {
            {"vehicleCapacityCost", Level::Hard, 1.0},
            {"vehicleCapacitiesCost", Level::Hard, 1.0},
            {"maxEndTimeCost", Level::Hard, 1.0},
            {"vehicleBreakCost", Level::Hard, 1.0},
            {"travelTimeCost", Level::Soft, 1.0},
            {"travelDistanceCost", Level::Soft, 0.0},
            {"maxTravelTimeCost", Level::Hard, 1.0},
            {"maxRouteDurationCost", Level::Hard, 1.0},
            {"vehicleMaxEndTimeCost", Level::Hard, 1.0},
            {"maxStopsCost", Level::Hard, 1.0},
            {"maxRouteRadiusCost", Level::Hard, 1.0},
            {"enclosingCircleRadiusCost", Level::Soft, 0.0},
            {"minCapacityUtilizationCost", Level::Soft, 1.0},
            {"routeDurationCost", Level::Soft, 0.0},
            {"latencyCost", Level::Soft, 0.0},
            {"vehicleFixedCost", Level::Soft, 1.0},
            {"visitOrderCost", Level::Hard, 1000.0},
            {"backhaulOrderCost", Level::Hard, 1000.0},
            {"profileForbiddenVisitCost", Level::Hard, 1000.0},
            {"profilePreferredVisitCost", Level::Soft, 600.0},
            {"visitGroupCost", Level::Hard, 1000.0, true},
            {"unassignedVisitsCost", Level::Medium, 1.0, true},
    };
    const auto rows = defaultConstraints().info();
    for (const Row& row : expected) {
        const auto found = std::find_if(rows.begin(), rows.end(),
                                        [&](const auto& info) { return info.name == row.name; });
        check(found != rows.end() && found->default_level == row.level &&
                      found->default_weight == row.weight && found->is_global == row.global &&
                      found->level_flippable && !found->reward &&
                      found->default_enabled == (row.weight > 0.0),
              std::string("info(): ") + row.name + " has its level and weight");
    }
    std::printf("\n");
}

optimaru::DecomposedObjective<VehicleRoutePlan>::LevelScores levelsWith(ConstraintAssembly assembly,
                                                                        VehicleRoutePlan& plan) {
    DecomposedCalculator calculator;
    std::move(assembly).into(calculator);
    calculator.rebuild(plan);
    calculator.score();
    return calculator.level_scores();
}

void verifyMediumLevel() {
    std::printf("== (l) Medium level ==\n");
    // Vehicle 0 serves visits 0 and 1; 2 and 3 are unassigned: 2 medium minutes, 200 s of driving.
    VehicleRoutePlan plan = buildHandInstance();
    plan.vehicles[0].visitIndices = {0, 1};
    plan.rebuildUnassignedPool();
    const Score levels = calculateScore(plan);
    check(levels.hard == 0 && levels.medium == -2 && levels.soft == -200,
          "the hand plan drops 2 medium minutes");

    {
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        calculator.rebuild(plan);
        const optimaru::Score engine = calculator.score();
        check(engine.hard == 0 && engine.soft == -200.0 - 2.0 * static_cast<double>(kMediumUnit),
              "default: medium folded into soft x 10^9");
        check(engine.hard == toEngineScore(levels).hard &&
                      engine.soft == toEngineScore(levels).soft,
              "default: the fold equals the Score adapter's");
        const auto levels = calculator.level_scores();
        check(levels.hard == 0 && levels.medium == -2.0 && levels.soft == -200.0,
              "levelScores() reports the unfolded levels");
    }
    {
        const auto levels = levelsWith(defaultConstraints().hard("unassignedVisitsCost"), plan);
        check(levels.hard == -2 && levels.medium == 0.0 && levels.soft == -200.0,
              "hard(): one hard unit per raw minute");
    }
    {
        const auto levels = levelsWith(defaultConstraints().soft("unassignedVisitsCost"), plan);
        check(levels.hard == 0 && levels.medium == 0.0 && levels.soft == -202.0,
              "soft(): one soft unit per raw minute, outside the fold");
    }
    {
        const auto levels =
                levelsWith(defaultConstraints().weight("unassignedVisitsCost", 3), plan);
        check(levels.hard == 0 && levels.medium == -6.0 && levels.soft == -200.0,
              "weight 3 stays in medium units");
    }
    {
        const auto levels = levelsWith(
                defaultConstraints().level("travelTimeCost", optimaru::Level::Medium), plan);
        check(levels.hard == 0 && levels.medium == -202.0 && levels.soft == 0.0,
              "level(Medium): travelTimeCost moves onto medium, one medium unit per second");
    }
    {
        const auto levels = levelsWith(defaultConstraints()
                                               .level("travelTimeCost", optimaru::Level::Medium)
                                               .weight("travelTimeCost", 0.5),
                                       plan);
        check(levels.hard == 0 && levels.medium == -102.0 && levels.soft == 0.0,
              "a weight on a moved constraint is in medium units");
    }
    std::printf("\n");
}

// Random walk with the medium term overridden: incremental == full recompute, and every preview ==
// the applied score.
void verifyMediumIncremental() {
    std::printf("== (l) Medium overrides: incremental == full, previews == applied ==\n");
    const std::vector<std::pair<std::string, std::function<ConstraintAssembly()>>> variants{
            {"default", [] { return defaultConstraints(); }},
            {"hard", [] { return defaultConstraints().hard("unassignedVisitsCost"); }},
            {"soft", [] { return defaultConstraints().soft("unassignedVisitsCost"); }},
            {"weight 3", [] { return defaultConstraints().weight("unassignedVisitsCost", 3); }},
            {"with travelTimeCost on medium",
             [] { return defaultConstraints().level("travelTimeCost", optimaru::Level::Medium); }},
    };
    using Descriptor = optimaru::SolutionTraits<VehicleRoutePlan>;
    for (const auto& variant : variants) {
        VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/17);
        std::mt19937_64 layout(23);
        randomizeRoutes(plan, layout, /*poolRate=*/0.15);
        plan.rebuildUnassignedPool();
        DecomposedCalculator calculator;
        variant.second().into(calculator);
        optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);
        std::mt19937_64 rng(41);
        int mismatches = 0;
        int mediumSteps = 0;
        for (int step = 0; step < 600; ++step) {
            const int list_count = Descriptor::list_count(plan);
            const int from = static_cast<int>(rng() % static_cast<std::uint64_t>(list_count));
            if (Descriptor::list_size(plan, from) == 0) continue;
            const int position = static_cast<int>(
                    rng() % static_cast<std::uint64_t>(Descriptor::list_size(plan, from)));
            const int element = Descriptor::element_at(plan, from, position);
            editor.remove(from, position);
            const int to = static_cast<int>(rng() % static_cast<std::uint64_t>(list_count));
            const int insert_at = static_cast<int>(
                    rng() % static_cast<std::uint64_t>(Descriptor::list_size(plan, to) + 1));
            editor.insert(to, insert_at, element);

            const optimaru::Score incremental = editor.score();
            DecomposedCalculator fresh;
            variant.second().into(fresh);
            fresh.rebuild(plan);
            const optimaru::Score full = fresh.score();
            if (fresh.level_scores().medium != 0.0) ++mediumSteps;
            if (incremental.hard != full.hard || std::fabs(incremental.soft - full.soft) > 1e-6)
                ++mismatches;
        }
        check(mismatches == 0, "unassignedVisitsCost " + variant.first +
                                       ": 600 random list moves, incremental == full recompute");
        if (variant.first != "hard" && variant.first != "soft")
            check(mediumSteps > 0, variant.first + ": the walk visits medium states");

        const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                editor, calculator, /*seed=*/9, /*trials=*/1500);
        check(parity.all_equal() && parity.declined == 0 && parity.previewed > 500,
              "unassignedVisitsCost " + variant.first +
                      ": every preview served and equal to the applied score");
    }
    std::printf("\n");
}

// on_new_best reports the levels of plan.score. At weight 10^7 on travelTimeCost soft passes 10^9,
// which unfolding the engine's soft would split into medium and soft. The last report is the
// returned solution.
void verifyPluginCallbackLevels() {
    std::printf("== (m) Plugin-path onNewBest levels == plan.score ==\n");
    VehicleRoutePlan plan = buildRandomInstance(25, 4, /*seed=*/9);
    plan.rebuildUnassignedPool();

    Solver::Config config;
    config.time_limit = std::chrono::seconds(10);
    config.step_limit = 3000;
    config.seed = 5;
    std::vector<Score> reports;
    config.on_new_best = [&](std::int64_t, const Score& best) { reports.push_back(best); };

    constexpr double kWeight = 1e7;
    DecomposedCalculator calculator;
    defaultConstraints().weight("travelTimeCost", kWeight).into(calculator);
    Solver(config).solve(plan, calculator);

    check(!reports.empty(), "onNewBest fired");
    check(plan.score.soft <= -kMediumUnit, "the final soft total is 10^9 or more");
    check(!reports.empty() && reports.back() == plan.score,
          "the last onNewBest score == plan.score (" + plan.score.str() + ")");
    // Folded, the reports strictly improve in the engine's (hard, soft) order.
    bool improving = true;
    for (std::size_t i = 1; i < reports.size(); ++i)
        improving = improving && toEngineScore(reports[i - 1]) < toEngineScore(reports[i]);
    check(improving, std::to_string(reports.size()) +
                             " reports, strictly improving once folded into the engine score");
    std::printf("\n");
}

// A copy of a default component, for add_instances(): the way the Python bindings build a repeated
// pick.
ConstraintAssembly copyOf(const std::string& name) {
    ConstraintAssembly copy = defaultConstraints();
    copy.only({name});
    return copy;
}

// The hand instance with a third vehicle. Vehicle 0 (capacity 4) on visits 0 1 drives 200 s and
// carries 6, vehicle 1 on visit 3 drives 400 s, vehicle 2 is idle, visit 2 is unassigned with 5
// penalty minutes. Raw per unit: travel [200, 400, 0, 0], capacity [2, 0, 0, 0]; unassigned total
// 5.
VehicleRoutePlan repeatInstance() {
    VehicleRoutePlan plan = buildHandInstance();
    Vehicle idle = plan.vehicles[1];
    idle.id = "2";
    plan.vehicles.push_back(idle);
    plan.vehicles[0].capacity = 4;
    plan.vehicles[0].visitIndices = {0, 1};
    plan.vehicles[1].visitIndices = {3};
    plan.visits[2].unassignedPenaltyMinutes = 5;
    plan.rebuildUnassignedPool();
    return plan;
}

DecomposedCalculator::LevelScores levelsOf(ConstraintAssembly assembly, VehicleRoutePlan plan) {
    return levelsWith(std::move(assembly), plan);
}

// Every kind of shaping at once: on components with a piecewise answer (travel, capacity), without
// one (latency, maxEndTime) and on the global.
ConstraintAssembly repeatedAssembly() {
    ConstraintAssembly assembly = defaultConstraints();
    assembly.offset("travelTimeCost", 3000.0).clip("travelTimeCost", false);
    assembly.offset("unassignedVisitsCost", 1.0);
    assembly.add_instances(std::move(copyOf("travelTimeCost")
                                             .weight("travelTimeCost", 0.001)
                                             .exponent("travelTimeCost", 2.0)
                                             .offset("travelTimeCost", 2000.0)));
    // On soft: hard refuses the literal formula with an offset.
    assembly.add_instances(std::move(copyOf("vehicleCapacityCost")
                                             .soft("vehicleCapacityCost")
                                             .weight("vehicleCapacityCost", 2.0)
                                             .offset("vehicleCapacityCost", 1.0)
                                             .clip("vehicleCapacityCost", false)));
    assembly.add_instances(std::move(copyOf("vehicleCapacityCost")
                                             .weight("vehicleCapacityCost", 2.0)
                                             .offset("vehicleCapacityCost", 1.0)));
    assembly.add_instances(std::move(copyOf("unassignedVisitsCost")
                                             .weight("unassignedVisitsCost", 2.0)
                                             .offset("unassignedVisitsCost", 3.0)
                                             .clip("unassignedVisitsCost", false)));
    assembly.add_instances(std::move(copyOf("maxEndTimeCost").offset("maxEndTimeCost", -2.0)));
    assembly.add_instances(std::move(copyOf("latencyCost")
                                             .weight("latencyCost", 0.01)
                                             .offset("latencyCost", 5000.0)
                                             .clip("latencyCost", false)));
    return assembly;
}

void verifyRepeatsAndOffsets() {
    std::printf("== (n) Repeated components, offset / clip ==\n");
    {
        VehicleRoutePlan plan = repeatInstance();
        ConstraintAssembly assembly = copyOf("travelTimeCost");
        assembly.add_instances(std::move(copyOf("travelTimeCost")
                                                 .weight("travelTimeCost", 0.5)
                                                 .exponent("travelTimeCost", 2.0)));
        DecomposedCalculator calculator;
        assembly.into(calculator);
        calculator.rebuild(plan);
        const optimaru::Score score = calculator.score();
        check(score.hard == 0 && score.soft == -(600.0 + 0.5 * (200.0 * 200.0 + 400.0 * 400.0)),
              "travel + 0.5 x travel^2 per vehicle: -(600 + 100000) soft");
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 2 && entries[0].unit_costs == entries[1].unit_costs &&
                      entries[0].unit_costs == std::vector<double>{200.0, 400.0, 0.0, 0.0} &&
                      entries[1].weight == 0.5 && entries[1].exponent == 2.0 &&
                      entries[1].default_weight == 1.0,
              "two instances, the same raw costs, each with its own knobs");
        check(entries.size() == 2 && entries[0].scoped && entries[1].scoped &&
                      entries[0].units == std::vector<int>{0, 1, 2} &&
                      entries[1].units == std::vector<int>{0, 1, 2},
              "a per-vehicle component evaluates the three vehicles, not the pool");
    }
    {
        // Threshold at 300 s: only vehicle 1's 400 - 300 counts.
        check(levelsOf(copyOf("travelTimeCost").offset("travelTimeCost", 300.0), repeatInstance())
                              .soft == -100.0,
              "threshold offset 300: 100");
        // Literal: (200 - 300) + (400 - 300) + (0 - 300) = -300. The idle vehicle counts, the
        // unassigned list does not.
        check(levelsOf(copyOf("travelTimeCost")
                               .offset("travelTimeCost", 300.0)
                               .clip("travelTimeCost", false),
                       repeatInstance())
                              .soft == 300.0,
              "literal offset 300: -100 + 100 - 300 -> +300 soft, the pool not charged");
        // A negative threshold offset adds 50 to every non-zero vehicle.
        check(levelsOf(copyOf("travelTimeCost").offset("travelTimeCost", -50.0), repeatInstance())
                              .soft == -700.0,
              "threshold offset -50: 250 + 450, the idle vehicle stays 0");
        check(levelsOf(copyOf("travelTimeCost")
                               .offset("travelTimeCost", -50.0)
                               .clip("travelTimeCost", false),
                       repeatInstance())
                              .soft == -750.0,
              "literal offset -50: 250 + 450 + 50");
        // Literal on soft, not rounded: (2 - 2.5) + (0 - 2.5) x 2 = -5.5.
        const auto literal = levelsOf(copyOf("vehicleCapacityCost")
                                              .soft("vehicleCapacityCost")
                                              .offset("vehicleCapacityCost", 2.5)
                                              .clip("vehicleCapacityCost", false),
                                      repeatInstance());
        check(literal.hard == 0 && literal.soft == 5.5,
              "capacity literal offset 2.5 on soft: -0.5 - 2.5 - 2.5 -> +5.5 soft");
        // A hard pick rounds per vehicle: travel at weight 0.005 beyond 100 s gives llround(0.5) +
        // llround(1.5) = 3 (2 when rounding the total).
        check(levelsOf(copyOf("travelTimeCost")
                               .hard("travelTimeCost")
                               .weight("travelTimeCost", 0.005)
                               .offset("travelTimeCost", 100.0),
                       repeatInstance())
                              .hard == -3,
              "travel on hard, threshold offset 100 at weight 0.005: llround per vehicle, -3 hard");
        // The global's total is shaped once: (5 - 2)^2 = 9 medium minutes.
        const auto global = levelsOf(copyOf("unassignedVisitsCost")
                                             .offset("unassignedVisitsCost", 2.0)
                                             .exponent("unassignedVisitsCost", 2.0),
                                     repeatInstance());
        check(global.medium == -9.0 && global.hard == 0 && global.soft == 0.0,
              "unassigned threshold offset 2, exponent 2: -(5 - 2)^2 medium");
        const auto reward = levelsOf(copyOf("unassignedVisitsCost")
                                             .offset("unassignedVisitsCost", 8.0)
                                             .clip("unassignedVisitsCost", false),
                                     repeatInstance());
        check(reward.medium == 3.0, "unassigned literal offset 8: 5 - 8 -> +3 medium");
        // The medium instances add up: 5 + 2 x 5.
        const auto twice = levelsOf(
                std::move(copyOf("unassignedVisitsCost")
                                  .add_instances(
                                          std::move(copyOf("unassignedVisitsCost")
                                                            .weight("unassignedVisitsCost", 2.0)))),
                repeatInstance());
        check(twice.medium == -15.0, "a repeated medium pick: -5 - 10 medium");
    }
    {
        // On hard the literal formula with an offset is refused at reset, for either sign and any
        // setter order: +2.5 would reward vehicles and cancel another's overload, -2.5 would charge
        // vehicles without a violation. Medium folds into soft and keeps it.
        auto resetRefusal = [](ConstraintAssembly assembly) {
            VehicleRoutePlan plan = repeatInstance();
            try {
                levelsWith(std::move(assembly), plan);
            } catch (const std::logic_error& error) {
                return std::string(error.what());
            }
            return std::string();
        };
        auto refusal = [](const std::string& name) {
            return "Constraint '" + name +
                   "' cannot use clip=false with a non-zero offset on a level that counts toward "
                   "the hard score (hard 0 must mean no violation)";
        };
        check(resetRefusal(copyOf("vehicleCapacityCost")
                                   .offset("vehicleCapacityCost", 2.5)
                                   .clip("vehicleCapacityCost", false)) ==
                              refusal("vehicleCapacityCost") &&
                      resetRefusal(copyOf("vehicleCapacityCost")
                                           .clip("vehicleCapacityCost", false)
                                           .offset("vehicleCapacityCost", -2.5)) ==
                              refusal("vehicleCapacityCost"),
              "capacity literal offset +-2.5 on hard (its default): refused at reset");
        check(resetRefusal(copyOf("travelTimeCost")
                                   .offset("travelTimeCost", 300.0)
                                   .clip("travelTimeCost", false)
                                   .hard("travelTimeCost")) == refusal("travelTimeCost"),
              "travel literal offset moved to hard afterwards: refused at reset");
        ConstraintAssembly repeated = copyOf("vehicleCapacityCost");
        repeated.add_instances(std::move(copyOf("vehicleCapacityCost")
                                                 .offset("vehicleCapacityCost", 1.0)
                                                 .clip("vehicleCapacityCost", false)));
        check(resetRefusal(std::move(repeated)) == refusal("vehicleCapacityCost"),
              "a repeated capacity instance with the literal offset on hard: refused at reset");
        check(resetRefusal(copyOf("vehicleCapacityCost").offset("vehicleCapacityCost", 2.5))
                              .empty() &&
                      resetRefusal(copyOf("vehicleCapacityCost").clip("vehicleCapacityCost", false))
                              .empty() &&
                      resetRefusal(copyOf("unassignedVisitsCost")
                                           .offset("unassignedVisitsCost", 8.0)
                                           .clip("unassignedVisitsCost", false))
                              .empty(),
              "allowed: a threshold offset or clip=false with offset 0 on hard, the literal "
              "offset on the into-soft medium");
    }
    using Descriptor = optimaru::SolutionTraits<VehicleRoutePlan>;
    {
        // Random walk: incremental == a fresh calculator of the same assembly.
        VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/17);
        std::mt19937_64 layout(29);
        randomizeRoutes(plan, layout, /*poolRate=*/0.15);
        plan.rebuildUnassignedPool();
        DecomposedCalculator calculator;
        repeatedAssembly().into(calculator);
        optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);
        std::mt19937_64 rng(43);
        int mismatches = 0;
        double drift = 0.0;
        const int steps = 1500;
        for (int step = 0; step < steps; ++step) {
            const int list_count = Descriptor::list_count(plan);
            const int from = static_cast<int>(rng() % static_cast<std::uint64_t>(list_count));
            if (Descriptor::list_size(plan, from) == 0) continue;
            const int position = static_cast<int>(
                    rng() % static_cast<std::uint64_t>(Descriptor::list_size(plan, from)));
            const int element = Descriptor::element_at(plan, from, position);
            editor.remove(from, position);
            const int to = static_cast<int>(rng() % static_cast<std::uint64_t>(list_count));
            const int insert_at = static_cast<int>(
                    rng() % static_cast<std::uint64_t>(Descriptor::list_size(plan, to) + 1));
            editor.insert(to, insert_at, element);

            const optimaru::Score incremental = editor.score();
            DecomposedCalculator fresh;
            repeatedAssembly().into(fresh);
            fresh.rebuild(plan);
            const optimaru::Score full = fresh.score();
            drift = std::max(drift, std::fabs(full.soft - incremental.soft));
            if (!optimaru::scores_agree(incremental, full)) ++mismatches;
        }
        std::printf("    largest soft drift %.3g\n", drift);
        check(mismatches == 0, std::to_string(steps) +
                                       " random list moves with repeated, shifted components: "
                                       "incremental == fresh");
    }
    {
        // Every preview == the applied score, re-checked under ScoreChecks::Full.
        VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/19);
        std::mt19937_64 layout(31);
        randomizeRoutes(plan, layout, /*poolRate=*/0.10);
        plan.rebuildUnassignedPool();
        DecomposedCalculator calculator;
        repeatedAssembly().into(calculator);
        optimaru::Editor<VehicleRoutePlan> editor(plan, calculator, optimaru::ScoreChecks::Full);
        editor.score();
        optimaru::testing::PreviewParity parity;
        bool corrupted = false;
        try {
            parity = optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/13,
                                                           /*trials=*/3000);
        } catch (const optimaru::ScoreMismatchError& error) {
            corrupted = true;
            std::printf("    %s\n", error.what());
        }
        std::printf("    %d moves checked, %d previewed, %d declined\n", parity.checked,
                    parity.previewed, parity.declined);
        check(!corrupted && parity.all_equal() && parity.declined == 0 && parity.previewed > 1000,
              "repeated, shifted components: every preview served and equal to the applied "
              "score (FULL_ASSERT)");
    }
    {
        VehicleRoutePlan plan = buildRandomInstance(25, 4, /*seed=*/9);
        plan.rebuildUnassignedPool();
        Solver::Config config;
        config.time_limit = std::chrono::seconds(2);
        config.step_limit = 1000;
        config.seed = 3;
        config.score_checks = optimaru::ScoreChecks::Full;
        config.ruin_recreate_unimproved_step_trigger = 200;
        config.ruin_recreate_polish_steps = 100;
        DecomposedCalculator calculator;
        repeatedAssembly().into(calculator);
        bool corrupted = false;
        try {
            Solver solver(config);
            solver.solve(plan, calculator);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        check(!corrupted, "FULL_ASSERT solve with repeated, shifted components");
        // plan.score rounds each level on its own.
        const auto levels = levelsWith(repeatedAssembly(), plan);
        check(!corrupted && plan.score.hard == levels.hard &&
                      plan.score.medium == optimaru::round_score_level(levels.medium, "medium") &&
                      plan.score.soft == optimaru::round_score_level(levels.soft, "soft"),
              "the reported levels == a fresh recompute of the same assembly");
    }
    std::printf("\n");
}

// A threshold with an offset < 0 charges every vehicle with a raw cost other than 0, so a raw cost
// that should be 0 must be exactly 0 on every path (the enclosing radius is real-valued). Previews,
// the incremental score and a fresh recompute agree, and the last on_new_best report is plan.score.
ConstraintAssembly negativeThresholdAssembly() {
    ConstraintAssembly assembly = defaultConstraints();
    assembly.offset("travelTimeCost", -60.0);
    assembly.offset("vehicleCapacityCost", -0.5);
    assembly.weight("enclosingCircleRadiusCost", 0.01).offset("enclosingCircleRadiusCost", -60.0);
    assembly.weight("routeDurationCost", 0.001).offset("routeDurationCost", -60.0);
    assembly.offset("unassignedVisitsCost", -1.0);
    assembly.add_instances(std::move(copyOf("travelTimeCost")
                                             .weight("travelTimeCost", 1e-4)
                                             .exponent("travelTimeCost", 2.0)
                                             .offset("travelTimeCost", -30.0)));
    return assembly;
}

void verifyNegativeThresholds() {
    std::printf("== (o) Negative thresholds: a fixed charge, computed exactly ==\n");
    {
        VehicleRoutePlan plan = buildRandomInstance(30, 5, /*seed=*/23);
        std::mt19937_64 layout(37);
        randomizeRoutes(plan, layout, /*poolRate=*/0.15);
        plan.rebuildUnassignedPool();
        DecomposedCalculator calculator;
        negativeThresholdAssembly().into(calculator);
        optimaru::Editor<VehicleRoutePlan> editor(plan, calculator, optimaru::ScoreChecks::Full);
        editor.score();
        optimaru::testing::PreviewParity parity;
        bool corrupted = false;
        try {
            parity = optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/71,
                                                           /*trials=*/3000);
        } catch (const optimaru::ScoreMismatchError& error) {
            corrupted = true;
            std::printf("    %s\n", error.what());
        }
        std::printf("    %d moves checked, %d previewed, %d declined\n", parity.checked,
                    parity.previewed, parity.declined);
        check(!corrupted && parity.all_equal() && parity.declined == 0 && parity.previewed > 1000,
              "negative thresholds: every preview equal to the applied score (FULL_ASSERT)");
    }
    {
        VehicleRoutePlan plan = buildRandomInstance(30, 5, /*seed=*/23);
        plan.rebuildUnassignedPool();
        Solver::Config config;
        config.time_limit = std::chrono::seconds(2);
        config.step_limit = 1000;
        config.seed = 11;
        config.score_checks = optimaru::ScoreChecks::Full;
        config.ruin_recreate_unimproved_step_trigger = 200;
        config.ruin_recreate_polish_steps = 100;
        DecomposedCalculator calculator;
        negativeThresholdAssembly().into(calculator);
        bool corrupted = false;
        try {
            Solver(config).solve(plan, calculator);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        check(!corrupted, "FULL_ASSERT solve with negative thresholds");
    }
    {
        VehicleRoutePlan plan = buildRandomInstance(30, 5, /*seed=*/23);
        plan.rebuildUnassignedPool();
        Solver::Config config;
        config.time_limit = std::chrono::seconds(10);
        config.step_limit = 20000;
        config.seed = 13;
        std::vector<Score> reports;
        config.on_new_best = [&](std::int64_t, const Score& best) { reports.push_back(best); };
        DecomposedCalculator calculator;
        negativeThresholdAssembly().into(calculator);
        Solver(config).solve(plan, calculator);
        const auto levels = levelsWith(negativeThresholdAssembly(), plan);
        check(plan.score.hard == levels.hard &&
                      plan.score.medium == optimaru::round_score_level(levels.medium, "medium") &&
                      plan.score.soft == optimaru::round_score_level(levels.soft, "soft"),
              "20000 steps: plan.score == a fresh recompute of the same assembly");
        check(!reports.empty() && reports.back() == plan.score,
              "the last onNewBest report (incremental) == plan.score (fresh)");
    }
    std::printf("\n");
}
}  // namespace

// The arrivals and break starts of vehicle 0 after calculateScore.
struct Timed {
    std::vector<Seconds> arrivals;
    std::vector<Seconds> breakStarts;
    std::vector<int> breakPositions;
    Seconds end = 0;
};

Timed timedRoute(VehicleRoutePlan plan) {
    calculateScore(plan);
    Timed timed;
    for (int visit : plan.vehicles[0].visitIndices)
        timed.arrivals.push_back(plan.visits[static_cast<std::size_t>(visit)].arrivalTime);
    timed.breakStarts = plan.vehicles[0].breakStartTimes;
    timed.breakPositions = plan.vehicles[0].breakPositions;
    timed.end = detail::routeMetrics(plan, 0, plan.vehicles[0].visitIndices).endTime;
    return timed;
}

bool refused(VehicleRoutePlan plan) {
    try {
        calculateScore(plan);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

void verifySchedulesAndLoads() {
    std::printf("== (p) Time windows, breaks and capacity dimensions ==\n");
    // Without breaks the route arrives at 100, 260, 420, 580 and ends at 640.
    {
        // A break of [200, 300] cannot wait for visit 1 (it would start at 320), so it goes before
        // the drive there: the vehicle waits at visit 0 from 160 to 200 and rests until 250. Every
        // later arrival moves by 90 s.
        VehicleRoutePlan plan = handRouted();
        plan.vehicles[0].breaks = {Break{200, 300, 50}};
        const Timed timed = timedRoute(plan);
        check(timed.arrivals == std::vector<Seconds>{100, 350, 510, 670} && timed.end == 730,
              "a break before driving moves the later arrivals");
        check(timed.breakStarts == std::vector<Seconds>{200} &&
                      timed.breakPositions == std::vector<int>{1},
              "the break starts at its earliest start, after visit 0");
        check(rawCosts(plan, "vehicleBreakCost")[0] == 0.0, "a break in its window costs 0");
    }
    {
        // Visit 2 opens at 600 and is reached at 420: a 100 s break from 430 fits in the wait and
        // moves nothing.
        VehicleRoutePlan plan = handRouted();
        plan.visits[2].minStartTime = 600;
        plan.vehicles[0].breaks = {Break{430, 500, 100}};
        const Timed timed = timedRoute(plan);
        check(timed.arrivals == std::vector<Seconds>{100, 260, 420, 760} &&
                      timed.breakStarts == std::vector<Seconds>{430} &&
                      timed.breakPositions == std::vector<int>{2},
              "a break taken while waiting moves nothing");
    }
    {
        // A break of [600, 700] can wait until the route ends at 640: taken after the last visit,
        // it moves the end to 700. One that starts at the end or later is not taken.
        VehicleRoutePlan plan = handRouted();
        plan.vehicles[0].breaks = {Break{600, 700, 60}, Break{800, 900, 60}};
        const Timed timed = timedRoute(plan);
        check(timed.arrivals == std::vector<Seconds>{100, 260, 420, 580} && timed.end == 700 &&
                      timed.breakStarts == std::vector<Seconds>{640, NULL_TIME} &&
                      timed.breakPositions == std::vector<int>{4, -1},
              "a break after the last visit moves the end; one past the end is not taken");
        plan.vehicles[0].visitIndices.clear();
        const Timed idle = timedRoute(plan);
        check(idle.breakStarts == std::vector<Seconds>{NULL_TIME, NULL_TIME} && idle.end == 0,
              "an idle vehicle takes no break");
    }
    {
        // Arrival 420 + 60 s misses [0, 300], so service waits for 500; visit 3 is reached at 660.
        VehicleRoutePlan plan = handRouted();
        plan.visits[2].timeWindows = {{0, 300}, {500, 1000}};
        const Timed timed = timedRoute(plan);
        check(timed.arrivals == std::vector<Seconds>{100, 260, 420, 660},
              "service waits for the next window");
        VehicleRoutePlan scored = plan;
        calculateScore(scored);
        check(scored.visits[2].minStartTime == 0 && scored.visits[2].maxEndTime == 1000,
              "the windows set min and max");
        VehicleRoutePlan one = handRouted();
        one.visits[2].timeWindows = {{0, 24 * 3600}};
    }
    {
        VehicleRoutePlan plan = handRouted();
        plan.visits[1].timeWindows = {{500, 400}};
        check(refused(plan), "a window that ends before it starts is refused");
        plan = handRouted();
        plan.visits[1].timeWindows = {{0, 500}, {400, 900}};
        check(refused(plan), "overlapping windows are refused");
        plan = handRouted();
        plan.vehicles[0].breaks = {Break{300, 200, 10}};
        check(refused(plan), "a break whose latest start is before its earliest is refused");
        plan = handRouted();
        plan.vehicles[0].breaks = {Break{300, 400, 10}, Break{100, 400, 10}};
        check(refused(plan), "breaks out of order are refused");
        plan = handRouted();
        plan.vehicles[0].capacities = {5};
        check(refused(plan), "vehicles with different dimensions are refused");
        plan = handRouted();
        plan.visits[0].demands = {1};
        check(refused(plan), "a demand without a capacity is refused");
    }
    {
        VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/21);
        for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
            Vehicle& vehicle = plan.vehicles[v];
            vehicle.capacities = {40, 400};
            vehicle.breaks = {Break{vehicle.departureTime + 2 * 3600,
                                    vehicle.departureTime + 3 * 3600, 30 * 60}};
        }
        for (std::size_t i = 0; i < plan.visits.size(); ++i) {
            Visit& visit = plan.visits[i];
            visit.demands = {static_cast<int>(i % 7), static_cast<int>(10 * (i % 5))};
            if (i % 3 == 0) {
                visit.timeWindows = {{visit.minStartTime, visit.minStartTime + 3600},
                                     {visit.minStartTime + 4 * 3600, visit.maxEndTime + 4 * 3600}};
            }
        }
        Solver::Config config;
        config.time_limit = std::chrono::seconds(2);
        config.step_limit = 1000;
        config.seed = 5;
        config.score_checks = optimaru::ScoreChecks::Full;
        bool corrupted = false;
        try {
            Solver(config).solve(plan);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        check(!corrupted, "FULL_ASSERT solve with windows, breaks and dimensions");
        VehicleRoutePlan again = plan;
        check(calculateScore(again) == plan.score, "plan.score == calculateScore");
    }
    std::printf("\n");
}

void verifyPickups() {
    std::printf("== (q) Loads picked up on the route ==\n");
    // Route 0 1 2 3, demand 3 each, visit 3's load picked up at visit 1: 9 on board from the depot,
    // then 6, 3 + 3, 3, 0.
    const auto pair = [](VehicleRoutePlan& p) {
        p.visits[1].groupIndex = 0;
        p.visits[3].groupIndex = 0;
        p.visits[3].afterVisitIndices = {1};
        p.visits[3].pickupVisitIndex = 1;
    };
    {
        VehicleRoutePlan plan = handRouted();
        pair(plan);
        plan.vehicles[0].capacity = 8;
        check(rawCosts(plan, "vehicleCapacityCost") == std::vector<double>{1.0, 0.0, 0.0},
              "the peak (9) and not the sum (12) is held against the capacity");
        plan.vehicles[0].capacity = 9;
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 0.0, "a peak at the capacity costs 0");
        // Picked up at visit 0: 9 from the depot, then 6 + 3, 6, 3, 0.
        plan.visits[0].groupIndex = 0;
        plan.visits[3].afterVisitIndices = {0, 1};
        plan.visits[3].pickupVisitIndex = 0;
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 0.0, "picked up at the first visit");
    }
    {
        // Demands (2, 30) each, visit 3 picked up at visit 1: peaks 6 and 90 against (5, 100).
        VehicleRoutePlan plan = handRouted();
        pair(plan);
        for (Vehicle& vehicle : plan.vehicles) vehicle.capacities = {5, 100};
        for (Visit& visit : plan.visits) visit.demands = {2, 30};
        check(rawCosts(plan, "vehicleCapacitiesCost") == std::vector<double>{1.0, 0.0, 0.0},
              "the peak in every dimension");
    }
    {
        // Visit 3 before its pickup counts as loaded at the depot: 12 against 10.
        VehicleRoutePlan plan = handRouted();
        pair(plan);
        plan.vehicles[0].visitIndices = {0, 3, 1, 2};
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 2.0,
              "a delivery before its pickup counts as loaded at the depot");
    }
    {
        VehicleRoutePlan plan = handRouted();
        pair(plan);
        plan.visits[3].afterVisitIndices.clear();
        check(refused(plan), "a pickup that is not one of the visits it comes after is refused");
    }
    {
        // Every third visit's load is picked up at the visit before it.
        VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/23);
        for (std::size_t i = 2; i < plan.visits.size(); i += 3) {
            Visit& pickup = plan.visits[i - 1];
            Visit& delivery = plan.visits[i];
            pickup.groupIndex = delivery.groupIndex = static_cast<int>(i);
            pickup.demand = 0;
            delivery.afterVisitIndices = {static_cast<int>(i) - 1};
            delivery.pickupVisitIndex = static_cast<int>(i) - 1;
        }
        for (Vehicle& vehicle : plan.vehicles) vehicle.capacities = {30};
        for (std::size_t i = 0; i < plan.visits.size(); ++i)
            plan.visits[i].demands = {static_cast<int>(i % 6)};
        Solver::Config config;
        config.time_limit = std::chrono::seconds(2);
        config.step_limit = 1000;
        config.seed = 7;
        config.score_checks = optimaru::ScoreChecks::Full;
        bool corrupted = false;
        try {
            Solver(config).solve(plan);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        check(!corrupted, "FULL_ASSERT solve with pickups");
        VehicleRoutePlan again = plan;
        check(calculateScore(again) == plan.score, "plan.score == calculateScore with pickups");
    }
    std::printf("\n");
}

// Appends a reload stop at the hand instance's depot; returns its index.
int addReload(VehicleRoutePlan& plan) {
    Visit visit;
    visit.id = "r" + std::to_string(plan.visits.size());
    visit.name = visit.id;
    visit.locationIndex = 0;
    visit.maxEndTime = 24 * 3600;
    visit.serviceDuration = 120;
    visit.reload = true;
    plan.visits.push_back(visit);
    return static_cast<int>(plan.visits.size()) - 1;
}

void verifyReloads() {
    std::printf("== (r) Reload stops ==\n");
    {
        // Demand 3 each against 10: 12 in one trip, two over.
        VehicleRoutePlan plan = handRouted();
        const int reload = addReload(plan);
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 2.0, "one trip holds the summed demand");
        // 0 1 r 2 3: 6, then 6.
        plan.vehicles[0].visitIndices = {0, 1, reload, 2, 3};
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 0.0, "each trip holds its own load");
        plan.vehicles[0].capacity = 5;
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 1.0, "the charge is the largest trip's");
        // Extra dimension, 2 each against 3: 4 per trip, one over.
        for (Vehicle& vehicle : plan.vehicles) vehicle.capacities = {3};
        for (int k = 0; k < 4; ++k) plan.visits[static_cast<std::size_t>(k)].demands = {2};
        check(rawCosts(plan, "vehicleCapacitiesCost")[0] == 1.0, "per trip in every dimension");
    }
    {
        // Visit 3's load, picked up at visit 1, rides past the reload stop: 0 1 r 2 3 carries 6, 3
        // + 3, 3 + 3, 3, 0.
        VehicleRoutePlan plan = handRouted();
        const int reload = addReload(plan);
        plan.visits[1].groupIndex = 0;
        plan.visits[3].groupIndex = 0;
        plan.visits[3].afterVisitIndices = {1};
        plan.visits[3].pickupVisitIndex = 1;
        plan.vehicles[0].visitIndices = {0, 1, reload, 2, 3};
        plan.vehicles[0].capacity = 5;
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 1.0, "a picked-up load rides on");
    }
    {
        VehicleRoutePlan plan = handRouted();
        const int reload = addReload(plan);
        const int spare = addReload(plan);
        plan.vehicles[0].visitIndices = {0, 1, reload, 2, 3};
        plan.vehicles[0].maxStops = 4;
        check(rawCosts(plan, "maxStopsCost")[0] == 0.0, "a reload stop is not a stop");
        check(plan.visits[static_cast<std::size_t>(spare)].unassignedPenalty() == 0,
              "a reload stop is optional by default");
        plan.visits[static_cast<std::size_t>(spare)].unassignedPenaltyMinutes = 4;
        check(rawCosts(plan, "unassignedVisitsCost")[0] == 4.0,
              "unless its penalty says otherwise");
    }
    {
        VehicleRoutePlan plan = handRouted();
        const int reload = addReload(plan);
        plan.visits[static_cast<std::size_t>(reload)].demand = 1;
        check(refused(plan), "a reload stop with a demand is refused");
    }
    {
        VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/29);
        // Reload stops do not count, so maxStopsCost takes no measure and walks the route.
        for (Vehicle& vehicle : plan.vehicles) {
            vehicle.capacity = 12;
            vehicle.maxStops = 6;
        }
        for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
            for (int k = 0; k < 2; ++k) {
                Visit visit;
                visit.id = "r" + std::to_string(v) + "-" + std::to_string(k);
                visit.name = visit.id;
                visit.locationIndex = plan.vehicles[v].startLocationIndex;
                visit.maxEndTime = 24 * 3600;
                visit.serviceDuration = 600;
                visit.reload = true;
                plan.visits.push_back(visit);
            }
        }
        Solver::Config config;
        config.time_limit = std::chrono::seconds(2);
        config.step_limit = 1000;
        config.seed = 7;
        config.score_checks = optimaru::ScoreChecks::Full;
        bool corrupted = false;
        try {
            Solver(config).solve(plan);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        check(!corrupted, "FULL_ASSERT solve with reload stops");
        VehicleRoutePlan again = plan;
        check(calculateScore(again) == plan.score,
              "plan.score == calculateScore with reload stops");
        check(plan.score.hard == 0, "the reload stops make the tight capacities feasible");
    }
    std::printf("\n");
}

void verifyBackhauls() {
    std::printf("== (s) Backhauls ==\n");
    {
        // Visits 2 and 3 become backhauls, demand 3 each against 10: leaves with 6, drops to 0,
        // collects 3 and 3. Peak 6.
        VehicleRoutePlan plan = handRouted();
        plan.visits[2].backhaul = true;
        plan.visits[3].backhaul = true;
        plan.vehicles[0].capacity = 5;
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 1.0, "deliveries first: peak 6");
        // Leaves with 6, collects 3, drops 3, collects 3 (9), drops 3. Peak 9.
        plan.vehicles[0].visitIndices = {2, 0, 3, 1};
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 4.0, "backhauls first: peak 9");
        // The reload stop unloads what was collected: 2 0 r 3 1 carries 3, 6, 3, then 3, 6, 3. Peak
        // 6.
        const int reload = addReload(plan);
        plan.vehicles[0].visitIndices = {2, 0, reload, 3, 1};
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 1.0, "a reload stop unloads backhauls");
        for (Vehicle& vehicle : plan.vehicles) vehicle.capacities = {3};
        for (int k = 0; k < 4; ++k) plan.visits[static_cast<std::size_t>(k)].demands = {1};
        check(rawCosts(plan, "vehicleCapacitiesCost")[0] == 0.0, "in every dimension: peak 2");
    }
    {
        VehicleRoutePlan plan = handRouted();
        plan.visits[0].backhaul = true;
        plan.vehicles[0].visitIndices = {0, 1, 2, 3};
        check(rawCosts(plan, "backhaulOrderCost")[0] == 0.0,
              "a vehicle without backhaulsLast mixes freely");
        plan.vehicles[0].backhaulsLast = true;
        check(plan.hasBackhaulsLast(), "the plan has a rear-loaded vehicle");
        check(rawCosts(plan, "backhaulOrderCost")[0] == 3.0,
              "a backhaul before three deliveries is three pairs");
        plan.visits[1].demand = 0;  // nothing to unload: not a delivery
        check(rawCosts(plan, "backhaulOrderCost")[0] == 2.0, "a visit with no load is free");
        const int reload = addReload(plan);
        plan.vehicles[0].visitIndices = {2, 0, reload, 3, 1};
        check(rawCosts(plan, "backhaulOrderCost")[0] == 0.0, "a reload stop starts a new trip");
        plan.vehicles[0].visitIndices = {2, 3, 1, 0};
        check(rawCosts(plan, "backhaulOrderCost")[0] == 0.0, "backhauls last cost nothing");
    }
    {
        // A pickup-and-delivery pair (1 -> 3) may go anywhere on a rear-loaded vehicle.
        VehicleRoutePlan plan = handRouted();
        plan.visits[0].backhaul = true;
        plan.visits[1].groupIndex = 0;
        plan.visits[1].demand = 0;
        plan.visits[3].groupIndex = 0;
        plan.visits[3].afterVisitIndices = {1};
        plan.visits[3].pickupVisitIndex = 1;
        plan.vehicles[0].backhaulsLast = true;
        plan.vehicles[0].visitIndices = {0, 1, 3, 2};
        check(rawCosts(plan, "backhaulOrderCost")[0] == 1.0,
              "only the depot delivery 2 counts against backhaul 0");
    }
    {
        VehicleRoutePlan plan = handRouted();
        const int reload = addReload(plan);
        plan.visits[static_cast<std::size_t>(reload)].backhaul = true;
        check(refused(plan), "a backhaul reload stop is refused");
    }
    {
        VehicleRoutePlan plan = handRouted();
        plan.visits[1].groupIndex = 0;
        plan.visits[3].groupIndex = 0;
        plan.visits[3].afterVisitIndices = {1};
        plan.visits[3].pickupVisitIndex = 1;
        plan.visits[1].backhaul = true;
        check(refused(plan), "a pickup at a backhaul visit is refused");
        plan.visits[1].backhaul = false;
        plan.visits[3].backhaul = true;
        check(refused(plan), "a backhaul with a pickup is refused");
    }
    {
        VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/31);
        for (std::size_t k = 0; k < plan.visits.size(); k += 3) plan.visits[k].backhaul = true;
        for (Vehicle& vehicle : plan.vehicles) vehicle.backhaulsLast = true;
        Solver::Config config;
        config.time_limit = std::chrono::seconds(2);
        config.step_limit = 1000;
        config.seed = 7;
        config.score_checks = optimaru::ScoreChecks::Full;
        bool corrupted = false;
        try {
            Solver(config).solve(plan);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        check(!corrupted, "FULL_ASSERT solve with backhauls");
        VehicleRoutePlan again = plan;
        check(calculateScore(again) == plan.score, "plan.score == calculateScore with backhauls");
        check(plan.score.hard == 0, "every rear-loaded route serves its backhauls last");
    }
    std::printf("\n");
}

// A plan with Vehicle::maxEndTime. `kind` 0: nothing waits (prefix sums); 1: windows that open
// after departure (time-window segments); 2: as 1 on two profiles, with a route that ends at
// another vehicle's depot; 3: as 1 without oneWindowEach, so every preview walks.
VehicleRoutePlan deadlinePlan(int kind) {
    VehicleRoutePlan plan = buildRandomInstance(30, 5, /*seed=*/41);
    std::mt19937_64 rng(13);
    for (Visit& visit : plan.visits) {
        if (kind == 0) {
            visit.minStartTime = 0;
            visit.maxEndTime = 48 * 3600;
        } else {
            visit.minStartTime = hourMinute(8, 0) + static_cast<Seconds>(rng() % (6 * 3600));
            visit.maxEndTime =
                    visit.minStartTime + visit.serviceDuration + static_cast<Seconds>(rng() % 7200);
        }
    }
    const Seconds start = kind == 0 ? 0 : hourMinute(7, 0);
    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        Vehicle& vehicle = plan.vehicles[v];
        vehicle.departureTime = start + static_cast<Seconds>(600 * v);
        vehicle.endLocationIndex = v % 2 == 1 ? vehicle.startLocationIndex : -1;
        // None on the first vehicle; before its departure on the last, so it is late even idle;
        // tight on the others.
        vehicle.maxEndTime = v == 0                          ? 0
                             : v + 1 == plan.vehicles.size() ? vehicle.departureTime - 60
                                                             : vehicle.departureTime + 3600 * v;
    }
    if (kind == 2) {
        Matrix slower = plan.durationMatrices.front();
        for (auto& row : slower)
            for (Seconds& cell : row) cell = cell * 3 / 2 + static_cast<Seconds>(rng() % 600);
        plan.durationMatrices.push_back(std::move(slower));
        plan.distanceMatrices.push_back(plan.distanceMatrices.front());
        for (std::size_t v = 0; v < plan.vehicles.size(); v += 2) plan.vehicles[v].profileIndex = 1;
        plan.vehicles[1].endLocationIndex = plan.vehicles[2].startLocationIndex;
    }
    plan.oneWindowEach = kind != 3;
    return plan;
}

void verifyVehicleDeadlineOnCorePath() {
    std::printf("== (t) Vehicle::maxEndTime ==\n");
    static const char* const kNames[] = {"no waiting", "waiting, time-window segments",
                                         "two profiles", "waiting, walked"};
    for (int kind = 0; kind < 4; ++kind) {
        VehicleRoutePlan plan = deadlinePlan(kind);
        DecomposedCalculator assembly;
        addDefaultConstraints(assembly);
        std::mt19937_64 rng(static_cast<std::uint64_t>(70 + kind));
        int mismatches = 0;
        bool bites = false;
        for (int round = 0; round < 200; ++round) {
            randomizeRoutes(plan, rng, /*poolRate=*/0.10);
            if (round % 10 == 0) plan.vehicles[2].visitIndices.clear();  // an idle deadline
            plan.rebuildUnassignedPool();
            const Score plugin = scoreWith(assembly, plan);
            const Score full = reference::score(plan);
            if (!(plugin == full)) {
                if (++mismatches <= 3) {
                    std::printf("  MISMATCH @round %d: plugin=%s full=%s\n", round,
                                plugin.str().c_str(), full.str().c_str());
                }
            }
            // The deadlines bite: the same layout without them scores higher.
            VehicleRoutePlan none = plan;
            for (Vehicle& vehicle : none.vehicles) vehicle.maxEndTime = 0;
            bites = bites || reference::score(none).hard > full.hard;
        }
        check(mismatches == 0,
              std::string(kNames[kind]) + ": assembly == the reference on 200 layouts");
        check(bites, std::string(kNames[kind]) + ": the vehicles' deadlines are charged");

        // Random walk: incremental == full, and every preview == the applied score.
        plan.rebuildUnassignedPool();
        DecomposedCalculator walker;
        addDefaultConstraints(walker);
        optimaru::Editor<VehicleRoutePlan> editor(plan, walker);
        using Descriptor = optimaru::SolutionTraits<VehicleRoutePlan>;
        int walkMismatches = 0;
        for (int step = 0; step < 600; ++step) {
            const int lists = Descriptor::list_count(plan);
            const int from = static_cast<int>(rng() % static_cast<std::uint64_t>(lists));
            if (Descriptor::list_size(plan, from) == 0) continue;
            const int position = static_cast<int>(
                    rng() % static_cast<std::uint64_t>(Descriptor::list_size(plan, from)));
            const int element = Descriptor::element_at(plan, from, position);
            editor.remove(from, position);
            const int to = static_cast<int>(rng() % static_cast<std::uint64_t>(lists));
            editor.insert(to,
                          static_cast<int>(rng() % static_cast<std::uint64_t>(
                                                           Descriptor::list_size(plan, to) + 1)),
                          element);
            if (!(fromEngineScore(editor.score()) == reference::score(plan))) ++walkMismatches;
        }
        check(walkMismatches == 0,
              std::string(kNames[kind]) +
                      ": incremental == the reference over 600 random list moves");
        const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                editor, walker, /*seed=*/static_cast<std::uint64_t>(29 + kind), /*trials=*/3000);
        check(parity.all_equal() && parity.previewed > 1000 && parity.declined == 0,
              std::string(kNames[kind]) + ": every preview served and equal to the applied score");
    }

    for (int kind : {0, 1, 2}) {
        VehicleRoutePlan plan = deadlinePlan(kind);
        for (Vehicle& vehicle : plan.vehicles) vehicle.visitIndices.clear();
        Solver::Config config;
        config.time_limit = std::chrono::milliseconds(1500);
        config.step_limit = 1000;
        config.seed = 5;
        config.score_checks = optimaru::ScoreChecks::Full;
        bool corrupted = false;
        try {
            Solver(config).solve(plan);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        DecomposedCalculator assembly;
        addDefaultConstraints(assembly);
        const Score stored = plan.score;
        check(!corrupted && stored == scoreWith(assembly, plan) && stored == calculateScore(plan),
              std::string(kNames[kind]) +
                      ": ScoreChecks::Full solve(plan) ends on the assembly's score");
    }
    std::printf("\n");
}

// A constraint that tells alike vehicles apart, as a zone or a skill per vehicle would: the moves
// into an empty vehicle then try every one instead of one per kind (SolutionTraits::lists_alike).
struct OnlyLastVehicleCost final : VrpUnitConstraint {
    explicit OnlyLastVehicleCost(double weight)
        : VrpUnitConstraint("onlyLastVehicleCost", weight, optimaru::Level::Hard) {}
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u) || u + 1 == static_cast<int>(p.vehicles.size())) return 0;
        return static_cast<double>(m.size());
    }
};

// How many fields an aggregate has: the most initializers its braces take.
struct AnyField {
    template <class T>
    operator T() const;
};
template <class T, class Seq, class = void>
struct BracesWith : std::false_type {};
template <class T, std::size_t... I>
struct BracesWith<T, std::index_sequence<I...>, std::void_t<decltype(T{(void(I), AnyField{})...})>>
    : std::true_type {};
template <class T, std::size_t N = 0>
constexpr std::size_t fieldCount() {
    if constexpr (BracesWith<T, std::make_index_sequence<N + 1>>::value)
        return fieldCount<T, N + 1>();
    else
        return N;
}

// A new field of Vehicle stops the build here. Compare it in lists_alike when a constraint reads
// it, then raise the count; otherwise the moves into an empty vehicle skip vehicles that differ in
// it. (An aggregate member held by value counts more than once.)
static_assert(
        fieldCount<Vehicle>() == 21,
        "Vehicle gained or lost a field: check SolutionTraits<VehicleRoutePlan>::lists_alike");

void verifyAlikeVehicles() {
    std::printf("== (u) Alike vehicles ==\n");
    using Descriptor = optimaru::SolutionTraits<VehicleRoutePlan>;
    VehicleRoutePlan plan = buildRandomInstance(6, 4, /*seed=*/21);
    for (Vehicle& vehicle : plan.vehicles) {
        const std::string id = vehicle.id;
        vehicle = plan.vehicles[0];
        vehicle.id = id;
        vehicle.capacity = 1000;
        vehicle.visitIndices.clear();
    }
    plan.rebuildUnassignedPool();
    const int pool = Descriptor::list_count(plan) - 1;
    check(Descriptor::lists_alike(plan, 0, 3), "vehicles with the same fields are alike");
    check(!Descriptor::lists_alike(plan, 0, pool), "the pool is alike to no vehicle");
    VehicleRoutePlan other = plan;
    other.vehicles[3].capacity = 999;
    check(!Descriptor::lists_alike(other, 0, 3), "another capacity: not alike");
    other = plan;
    other.vehicles[3].breaks.push_back(Break{});
    check(!Descriptor::lists_alike(other, 0, 3), "a vehicle with breaks: not alike");

    DecomposedCalculator defaults;
    addDefaultConstraints(defaults);
    check(!defaults.alike_lists_score_alike(), "an assembly answers once reset");
    defaults.rebuild(plan);
    check(defaults.alike_lists_score_alike(), "so do the default constraints");
    DecomposedCalculator idle;
    defaultConstraints().add(std::make_unique<OnlyLastVehicleCost>(0.0)).into(idle);
    idle.rebuild(plan);
    check(idle.alike_lists_score_alike(), "a constraint at weight 0 tells nothing apart");

    DecomposedCalculator custom;
    defaultConstraints().add(std::make_unique<OnlyLastVehicleCost>(1.0)).into(custom);
    custom.rebuild(plan);
    check(!custom.alike_lists_score_alike(),
          "a constraint that keeps the default tells alike vehicles apart");
    Solver::Config config;
    config.time_limit = std::chrono::seconds(10);
    config.step_limit = 3000;
    config.seed = 3;
    Solver(config).solve(plan, custom);
    const std::size_t last = plan.vehicles.size() - 1;
    bool othersIdle = true;
    for (std::size_t v = 0; v < last; ++v)
        othersIdle = othersIdle && plan.vehicles[v].visitIndices.empty();
    check(plan.score.hard == 0 && othersIdle, "no visit on the vehicles the constraint forbids");
    check(!plan.vehicles[last].visitIndices.empty(),
          "the last vehicle, alike to the first, is reached from empty (" +
                  std::to_string(plan.vehicles[last].visitIndices.size()) + " visits)");

    // Two kinds of three vehicles (capacity 1000 and 500), all but the first empty: one empty
    // vehicle per kind when grouped, every one when not. Vehicles of one kind preview the same
    // score.
    VehicleRoutePlan mixed = buildRandomInstance(8, 6, /*seed=*/22);
    for (std::size_t v = 0; v < mixed.vehicles.size(); ++v) {
        const std::string id = mixed.vehicles[v].id;
        mixed.vehicles[v] = mixed.vehicles[0];
        mixed.vehicles[v].id = id;
        mixed.vehicles[v].capacity = v < 3 ? 1000 : 500;
        mixed.vehicles[v].visitIndices.clear();
    }
    mixed.vehicles[0].visitIndices = {0, 1, 2, 3};
    mixed.rebuildUnassignedPool();
    optimaru::EmptyListKinds<Descriptor, VehicleRoutePlan> kinds;
    auto visited = [&](int skip, bool grouped) {
        std::vector<int> out;
        kinds.for_each_empty(mixed, skip, Descriptor::list_count(mixed) - 1, grouped, [&](int l) {
            out.push_back(l);
            return false;
        });
        return out;
    };
    check(visited(-1, true) == std::vector<int>{1, 3}, "grouped: one empty vehicle of each kind");
    check(visited(1, true) == std::vector<int>{2, 3},
          "grouped: the next of a kind when one is skipped");
    check(visited(-1, false) == std::vector<int>{1, 2, 3, 4, 5},
          "not grouped: every empty vehicle");
    DecomposedCalculator assembly;
    addDefaultConstraints(assembly);
    assembly.rebuild(mixed);
    bool same = true;
    for (int p = 0; p < 4; ++p) {
        optimaru::Score a, b, c, d;
        const bool served = assembly.preview_segment_move(0, p, 1, 1, 0, a) &&
                            assembly.preview_segment_move(0, p, 1, 2, 0, b) &&
                            assembly.preview_segment_move(0, p, 1, 3, 0, c) &&
                            assembly.preview_segment_move(0, p, 1, 5, 0, d);
        same = same && served && a == b && c == d;
    }
    check(same, "a visit previews the same score in every empty vehicle of its kind");

    // A vehicle without the limit is out of the scope, but not with a literal offset.
    // constraint_costs() lists every vehicle either way.
    for (bool literal : {false, true}) {
        DecomposedCalculator limits;
        ConstraintAssembly stops = defaultConstraints();
        stops.only({"maxStopsCost"});
        if (literal)
            stops.soft("maxStopsCost").offset("maxStopsCost", 1.0).clip("maxStopsCost", false);
        stops.into(limits);
        mixed.vehicles[0].maxStops = 3;
        limits.rebuild(mixed);
        const auto& constraint = *limits.unit_constraint_list().front();
        const std::size_t evaluated = constraint.scoped_units()->size();
        check(evaluated == (literal ? mixed.vehicles.size() : 1u),
              std::string(literal ? "literal offset: every vehicle evaluated"
                                  : "offset 0: only the vehicle with maxStops evaluated"));
        bool all = false;
        for (const auto& entry : limits.constraint_costs()) {
            if (entry.name == "maxStopsCost") all = entry.units.size() == mixed.vehicles.size();
        }
        check(all, "constraint_costs() lists every vehicle as units");
    }
    mixed.vehicles[0].maxStops = 0;

    // A constraint on something the plan lacks leaves every vehicle out; a reset on a plan that has
    // it brings them back.
    {
        DecomposedCalculator order;
        ConstraintAssembly picked = defaultConstraints();
        picked.only({"visitOrderCost"});
        picked.into(order);
        order.rebuild(mixed);
        const auto& constraint = *order.unit_constraint_list().front();
        check(constraint.scoped_units()->empty(),
              "no order between visits: visitOrderCost evaluates no vehicle");
        mixed.visits[1].afterVisitIndices = {0};
        order.rebuild(mixed);
        check(constraint.scoped_units()->size() == mixed.vehicles.size(),
              "an order between visits: visitOrderCost evaluates every vehicle");
        mixed.visits[1].afterVisitIndices.clear();
    }
    {
        DecomposedCalculator deadline;
        ConstraintAssembly picked = defaultConstraints();
        picked.only({"vehicleMaxEndTimeCost"});
        picked.into(deadline);
        std::vector<Seconds> saved;
        for (Vehicle& vehicle : mixed.vehicles) {
            saved.push_back(vehicle.maxEndTime);
            vehicle.maxEndTime = 0;
        }
        mixed.vehicles[1].maxEndTime = 36000;
        deadline.rebuild(mixed);
        const auto& constraint = *deadline.unit_constraint_list().front();
        const std::vector<int>* scope = constraint.scoped_units();
        check(scope->size() == 1 && scope->front() == 1,
              "vehicleMaxEndTimeCost evaluates only the vehicle with a deadline");
        for (std::size_t v = 0; v < mixed.vehicles.size(); ++v)
            mixed.vehicles[v].maxEndTime = saved[v];
    }
    {
        // backhaulOrderCost: no vehicle on a plan without backhauls, else the rear-loaded ones.
        DecomposedCalculator backhauls;
        ConstraintAssembly picked = defaultConstraints();
        picked.only({"backhaulOrderCost"});
        picked.into(backhauls);
        mixed.vehicles[2].backhaulsLast = true;
        backhauls.rebuild(mixed);
        const auto& constraint = *backhauls.unit_constraint_list().front();
        check(constraint.scoped_units()->empty(),
              "no backhaul in the plan: backhaulOrderCost evaluates no vehicle");
        mixed.visits[0].backhaul = true;
        backhauls.rebuild(mixed);
        const std::vector<int>* scope = constraint.scoped_units();
        check(scope->size() == 1 && scope->front() == 2,
              "a backhaul: backhaulOrderCost evaluates only the rear-loaded vehicle");
        mixed.visits[0].backhaul = false;
        mixed.vehicles[2].backhaulsLast = false;
    }
    for (const char* name : {"profileForbiddenVisitCost", "profilePreferredVisitCost"}) {
        // No vehicle while no entry lists a visit. Once vehicle 0's entry lists one: only vehicle 0
        // for the forbidden visits, every vehicle for the preferred ones, because serving another
        // vehicle's preferred visit costs.
        const bool forbidden = std::string(name) == "profileForbiddenVisitCost";
        DecomposedCalculator profiles;
        ConstraintAssembly picked = defaultConstraints();
        picked.only({name});
        picked.into(profiles);
        mixed.profileVisits = {ProfileVisits{}};
        mixed.vehicles[0].profileVisitsIndex = 0;
        profiles.rebuild(mixed);
        const auto& constraint = *profiles.unit_constraint_list().front();
        check(constraint.scoped_units()->empty(),
              std::string("an entry that lists no visit: ") + name + " evaluates no vehicle");
        (forbidden ? mixed.profileVisits[0].forbiddenVisitIndices
                   : mixed.profileVisits[0].preferredVisitIndices) = {0};
        profiles.rebuild(mixed);
        const std::vector<int>* scope = constraint.scoped_units();
        check(forbidden ? scope->size() == 1 && scope->front() == 0
                        : scope->size() == mixed.vehicles.size(),
              std::string(name) + (forbidden
                                           ? " evaluates only the vehicle that forbids a visit"
                                           : " evaluates every vehicle once a visit is preferred"));
        mixed.profileVisits.clear();
        mixed.vehicles[0].profileVisitsIndex = -1;
    }
    std::printf("\n");
}

// mark_changed() marks exactly the elements that a change gave a new predecessor or successor.
void verifyMarkChanged() {
    std::printf("== (v) Marking near a change ==\n");
    using Descriptor = optimaru::SolutionTraits<VehicleRoutePlan>;
    using Search = optimaru::GranularLocalSearch<VehicleRoutePlan>;
    std::mt19937_64 rng(31);
    int wrong = 0, moves = 0;
    for (int round = 0; round < 300; ++round) {
        VehicleRoutePlan plan =
                buildRandomInstance(30, 4, /*seed=*/40 + static_cast<std::uint64_t>(round % 5));
        randomizeRoutes(plan, rng, /*poolRate=*/0.0);
        plan.rebuildUnassignedPool();
        optimaru::ElementIndex<VehicleRoutePlan> index;
        index.build(plan);
        optimaru::Neighborhoods nearby;
        Search search(index, nearby, 3);
        const int lists = Descriptor::list_count(plan) - 1;  // without the unassigned list
        const int l1 = static_cast<int>(rng() % static_cast<std::uint64_t>(lists));
        const int l2 = static_cast<int>(rng() % static_cast<std::uint64_t>(lists));
        std::vector<int> old1, old2;
        Search::copy_list(plan, l1, old1);
        Search::copy_list(plan, l2, old2);
        // A random edit of l1 and l2: reverse a range, move a segment, or swap tails.
        std::vector<int>& a = plan.vehicles[static_cast<std::size_t>(l1)].visitIndices;
        std::vector<int>& b = plan.vehicles[static_cast<std::size_t>(l2)].visitIndices;
        if (a.size() < 2) continue;
        const std::size_t i = rng() % a.size(), j = rng() % a.size();
        switch (round % 3) {
            case 0:
                std::reverse(a.begin() + static_cast<long>(std::min(i, j)),
                             a.begin() + static_cast<long>(std::max(i, j)) + 1);
                break;
            case 1: {
                if (l1 == l2) continue;
                const std::size_t len = std::min<std::size_t>(1 + rng() % 3, a.size() - i);
                std::vector<int> piece(a.begin() + static_cast<long>(i),
                                       a.begin() + static_cast<long>(i + len));
                a.erase(a.begin() + static_cast<long>(i), a.begin() + static_cast<long>(i + len));
                const std::size_t at = b.empty() ? 0 : rng() % (b.size() + 1);
                b.insert(b.begin() + static_cast<long>(at), piece.begin(), piece.end());
                break;
            }
            default: {
                if (l1 == l2 || b.empty()) continue;
                const std::size_t k = rng() % (b.size() + 1);
                std::vector<int> ta(a.begin() + static_cast<long>(i), a.end());
                std::vector<int> tb(b.begin() + static_cast<long>(k), b.end());
                a.resize(i);
                b.resize(k);
                a.insert(a.end(), tb.begin(), tb.end());
                b.insert(b.end(), ta.begin(), ta.end());
            }
        }
        ++moves;
        search.unmark_all(plan);
        search.mark_changed(plan, old1, l1);
        if (l2 != l1) search.mark_changed(plan, old2, l2);
        // Expected: the elements new to their list, and those whose neighbors differ.
        auto neighbours = [](const std::vector<int>& list, int e) {
            for (std::size_t p = 0; p < list.size(); ++p) {
                if (list[p] == e)
                    return std::make_pair(p > 0 ? list[p - 1] : -1,
                                          p + 1 < list.size() ? list[p + 1] : -1);
            }
            return std::make_pair(-2, -2);  // not in the list
        };
        for (int l : {l1, l2}) {
            const std::vector<int>& old = l == l1 ? old1 : old2;
            for (int e : plan.vehicles[static_cast<std::size_t>(l)].visitIndices) {
                const bool expected =
                        neighbours(old, e) !=
                        neighbours(plan.vehicles[static_cast<std::size_t>(l)].visitIndices, e);
                if (expected != search.marked(e)) ++wrong;
            }
        }
    }
    check(moves > 100 && wrong == 0, "every element with new neighbours is marked, and no other (" +
                                             std::to_string(moves) + " edits)");
    std::printf("\n");
}

void verifyTimeWindowProximity() {
    std::printf("== (w) Time windows in the nearby lists ==\n");
    auto window = [](Seconds open, Seconds close, Seconds service) {
        Visit v;
        v.minStartTime = open;
        v.maxEndTime = close;
        v.serviceDuration = service;
        return NearbyWindow::of(v);
    };
    const NearbyWindow morning = window(0, 1000, 100);  // served by 900 at the latest
    const NearbyWindow afternoon = window(5000, 6000, 100);
    const NearbyWindow overlap = window(500, 2000, 100);
    // Leaving `morning` as late as possible arrives at 900 + 100 + 50 = 1050, 3950 before the
    // afternoon opens.
    check(timeWindowProximity(morning, afternoon, 50.0, 0.5, 1.0) == 50.0 + 0.5 * 3950.0,
          "waiting is weighed");
    // The earliest finish 5100 plus 50 is 4250 past the morning's latest start 900.
    check(timeWindowProximity(afternoon, morning, 50.0, 0.5, 2.0) == 50.0 + 2.0 * 4250.0,
          "lateness is weighed");
    check(timeWindowProximity(morning, overlap, 50.0, 0.5, 1.0) == 50.0,
          "overlapping windows add nothing");
    check(timeWindowProximity(morning, afternoon, 50.0, 0.0, 0.0) == 50.0,
          "both weights 0: the driving time");
    // The nearer direction: here the wait from the morning.
    check(timeWindowProximityEitherWay(afternoon, morning, 70.0, 50.0, 0.5, 2.0) ==
                  50.0 + 0.5 * 3950.0,
          "the nearer of both directions, each with its own leg");
    std::printf("\n");
}

// Within a preview (preview_pass) RouteSumsContext keeps two candidate routes. A third one, or a
// question outside a preview, is answered afresh, and no slot is served in another pass.
void verifyCandidateSlots() {
    std::printf("== (x) The candidate slots ==\n");
    VehicleRoutePlan plan = buildRandomInstance(12, 3, /*seed=*/41);
    plan.vehicles[0].visitIndices = {0, 1, 2, 3};
    plan.vehicles[1].visitIndices = {4, 5, 6, 7};
    plan.vehicles[2].visitIndices = {8, 9};
    plan.rebuildUnassignedPool();
    for (std::size_t i = 0; i < plan.visits.size(); ++i)
        plan.visits[i].maxEndTime = plan.vehicles[0].departureTime + static_cast<Seconds>(60 * i);
    plan.oneWindowEach = true;  // timed from the segments
    const optimaru::ListPiece first[] = {{0, 0, 2, false}, {1, 1, 4, true}, {-1, 10, 11, false}};
    const optimaru::ListPiece second[] = {{1, 0, 1, false}, {0, 2, 4, false}};
    const optimaru::ListPiece third[] = {{2, 0, 2, true}, {-1, 11, 12, false}};
    struct Answer {
        std::int64_t capacity = 0, travel = 0, penalty = 0, late = -1;
        bool operator==(const Answer& o) const {
            return capacity == o.capacity && travel == o.travel && penalty == o.penalty &&
                   late == o.late;
        }
    };
    auto ask = [](detail::RouteSumsContext& context, int vehicle, const optimaru::ListPiece* pieces,
                  int count) {
        Answer a;
        a.capacity = context.capacityOver(vehicle, pieces, count);
        a.travel = context.travelSeconds(vehicle, pieces, count);
        a.penalty = context.routedPenalty(vehicle, pieces, count);
        if (!context.lateMinutes(vehicle, pieces, count, a.late)) a.late = -1;
        return a;
    };
    auto fresh = [&](int vehicle, const optimaru::ListPiece* pieces, int count) {
        detail::RouteSumsContext context;
        context.prepare(plan);
        context.requireLateness();
        return ask(context, vehicle, pieces, count);
    };

    detail::RouteSumsContext context;
    context.prepare(plan);
    context.requireLateness();
    context.preview_pass = 1;
    const Answer a0 = ask(context, 0, first, 3);
    const Answer a1 = ask(context, 1, second, 2);
    const Answer a2 = ask(context, 2, third, 2);  // past the two slots
    check(a0 == fresh(0, first, 3) && a1 == fresh(1, second, 2) && a2 == fresh(2, third, 2),
          "three candidate routes in one preview: each answered as on its own");
    check(a0.late > 0 && a1.late > 0 && a2.late > 0, "the candidate routes are timed and late");
    check(ask(context, 0, first, 3) == a0 && ask(context, 1, second, 2) == a1,
          "the two kept routes are served from their slots");

    // A list change before the next preview.
    plan.vehicles[0].visitIndices[1] = 11;
    plan.unassignedVisitIndices = {1, 10};
    context.on_list_changed(0);
    context.on_list_changed(static_cast<int>(plan.vehicles.size()));
    context.preview_pass = 2;
    const Answer changed = ask(context, 0, first, 3);
    check(changed == fresh(0, first, 3) && !(changed == a0),
          "after a list change the same pieces are answered on the new list");
    context.preview_pass = 0;
    check(ask(context, 1, second, 2) == fresh(1, second, 2),
          "outside a preview a route is answered afresh");
    std::printf("\n");
}

// The radius does not depend on the order of the stops, to the last digit. Otherwise a descent
// would reorder routes for gains of rounding noise.
void verifyRadiusIgnoresTheOrder() {
    std::printf("== (y) The enclosing radius of the same stops ==\n");
    using Descriptor = optimaru::SolutionTraits<VehicleRoutePlan>;
    int applied = 0, reordered = 0;
    for (std::uint64_t seed = 1; seed <= 20; ++seed) {
        VehicleRoutePlan plan = buildRandomInstance(12, 1, seed);
        std::mt19937_64 rng(seed);
        randomizeRoutes(plan, rng, /*poolRate=*/0.0);
        plan.rebuildUnassignedPool();
        const EnclosingCircleRadiusCost radius;
        std::vector<int> order = plan.vehicles[0].visitIndices;
        const double before = radius.cost(plan, 0, order);
        for (int i = 0; i < 50; ++i) {
            optimaru::random_shuffle(order.begin(), order.end(), rng);
            if (radius.cost(plan, 0, order) != before) ++reordered;
        }
        ConstraintAssembly assembly;
        assembly.emplace<EnclosingCircleRadiusCost>();
        assembly.weight("enclosingCircleRadiusCost", 1.0);
        DecomposedCalculator calculator;
        assembly.into(calculator);
        optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);
        optimaru::ElementIndex<VehicleRoutePlan> index;
        index.build(plan);
        optimaru::Neighborhoods nearby;
        nearby.build(static_cast<int>(plan.visits.size()), 11,
                     [](int a, int b) { return std::fabs(static_cast<double>(a - b)); });
        optimaru::GranularLocalSearch<VehicleRoutePlan> search(index, nearby, 3);
        search.mark_all(plan);
        applied += search.run(editor, rng, Descriptor::list_count(plan) - 1, 100000);
    }
    check(reordered == 0, "the same radius in every order (" + std::to_string(reordered) +
                                  " of 1000 orders differ)");
    check(applied == 0, "a descent applies no move (" + std::to_string(applied) + " applied)");
    std::printf("\n");
}

int main() {
    verifyAssemblyParity();
    verifyIncremental();
    verifyDefaultWalk();
    verifyPartialAssemblies();
    verifyOverrides();
    verifyConstraintTotals();
    verifyFullAssertSolve();
    verifyPreviews();
    verifyPiecewiseByHand();
    verifyTimeLimitOnPluginPath();
    verifyRawCostsByHand();
    verifyCatalog();
    verifyMediumLevel();
    verifyMediumIncremental();
    verifyPluginCallbackLevels();
    verifyRepeatsAndOffsets();
    verifyNegativeThresholds();
    verifySchedulesAndLoads();
    verifyPickups();
    verifyReloads();
    verifyBackhauls();
    verifyVehicleDeadlineOnCorePath();
    verifyAlikeVehicles();
    verifyMarkChanged();
    verifyTimeWindowProximity();
    verifyCandidateSlots();
    verifyRadiusIgnoresTheOrder();

    if (failures == 0) {
        std::printf("All vehicle-routing plugin checks PASSED.\n");
        return 0;
    }
    std::printf("%d vehicle-routing plugin check(s) FAILED.\n", failures);
    return 1;
}
