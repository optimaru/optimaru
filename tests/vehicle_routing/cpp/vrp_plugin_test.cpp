// Plugin-assembly (vrp/constraints.hpp) tests, engine test/ style: check() + a
// non-zero exit on any failure.
//   (a) the default assembly on the engine's DecomposedObjective
//       reproduces the monolithic score bit-for-bit on 300 random route
//       layouts (unassigned visits included)
//   (b) incremental score == full recompute across 1500 random sequence moves
//       driven through the engine's Editor protocol (plugin path)
//   (c) partial assemblies: each component isolates its own term
//   (d) weight / level overrides
//   (e) constraint_totals() explains exactly the reported score
//   (f) a 2-second solve(plan, calculator) under ScoreChecks::Full
//   (g) the assembly's move previews equal the applied score; a global
//       without the preview contract switches previews off
//   (h) a short time limit holds on the plugin path, whose previews cost
//       O(route) and whose strategies therefore read the termination
//   (i) piecewise previews by hand
//   (j) every component's raw cost by hand: one positive and one zero case
//   (k) the catalog (info()) == each component's kDefaultWeight / kDefaultLevel
//   (l) the medium level: fold, hard() / soft() / weight on
//       unassignedVisitsCost, and incremental == full and previews ==
//       applied score with those overrides
//   (m) on_new_best on the plugin path reports the same levels as plan.score
//   (n) repeated components and the offset / clip knobs: a hand-calculated
//       repeat (travel + 0.5 x travel^2), threshold / literal / negative
//       offsets by hand (an idle vehicle counts in literal mode, the pool
//       never does), the global's total shaped once, the literal formula
//       refused on hard at reset and kept on soft and medium, incremental ==
//       a fresh recompute over a random walk, every preview == the applied
//       score under ScoreChecks::Full and a ScoreChecks::Full solve with repeated,
//       shifted components
//   (o) negative thresholds (a fixed charge per non-zero vehicle, real-valued
//       radius included): previews == applied score under ScoreChecks::Full, a
//       ScoreChecks::Full solve, and after a 20000-step solve plan.score == a fresh
//       recompute == the last (incremental) on_new_best report
//   (p) time windows, breaks and capacity dimensions: raw costs by hand,
//       arrivals and break starts where walkSchedule puts them, the checks
//       that refuse a malformed plan, and a ScoreChecks::Full solve(plan) of
//       a plan with all three on the default assembly
//   (q) loads picked up on the route (pickupVisitIndex): the peak load by
//       hand in both capacity costs, the check that refuses a pickup outside
//       afterVisitIndices, and a ScoreChecks::Full solve(plan) of paired
//       pickups and depot deliveries on the default assembly
//   (r) reload stops (Visit::reload): the per-trip peak by hand in both
//       capacity costs, with a pickup riding past a reload stop, maxStopsCost
//       and the unassigned penalty leaving reload stops out, the check that
//       refuses a loaded reload stop, and a ScoreChecks::Full solve(plan) of a
//       plan with reload stops at every depot on the default assembly
//   (s) backhauls (Visit::backhaul, Vehicle::backhaulsLast): the peak load by
//       hand with a backhaul riding to a reload stop, backhaulOrderCost by
//       hand (pairs per trip, a reload stop resetting it, zero-demand and
//       pickup-and-delivery visits left out), the checks that refuse a
//       backhaul reload stop or pickup, and a ScoreChecks::Full solve(plan)
//       of a rear-loaded fleet that ends with every backhaul last
//   (t) the vehicle's own deadline (Vehicle::maxEndTime) on the core
//       path: the default assembly, ScoreCalculator::score and the core
//       calculator agree on random layouts of a plan without
//       waiting, one with waiting (time-window segments) and one with two
//       profiles, open routes and round trips, and a vehicle that is late
//       even idle; the core calculator's previews equal the applied
//       score; a ScoreChecks::Full solve(plan) ends on the assembly's score
//   (u) alike vehicles, and the vehicles each per-vehicle constraint evaluates
//   (v) marking near a change
//   (w) time windows in the nearby lists
//   (x) the candidate slots of RouteSumsContext: two routes kept within a
//       preview, a third answered afresh, none served across a list change
//   (y) the fused assembly: its score equals the assembly's under random
//       knobs, its previews equal its applied score, and what it does not
//       compute is not fused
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

#include "optimaru/search/strategies/granular_local_search.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/testing/preview_parity.hpp"
#include "vrp/constraints.hpp"
#include "vrp/constraints/route_sums.hpp"
#include "vrp/model/demo_data.hpp"
#include "vrp/model/domain.hpp"
#include "vrp/model/nearby.hpp"
#include "vrp/score/core_calculator.hpp"
#include "vrp/score/fused_calculator.hpp"
#include "vrp/score/score_calculator.hpp"
#include "vrp/solver.hpp"
#include "optimaru/testing/check.hpp"

using namespace vrp;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

// The five constraints ScoreCalculator::score computes, at their defaults: what the
// checks against it compare, so that a constraint added to the defaults does not
// change them.
ConstraintAssembly coreFive() {
    ConstraintAssembly picks = defaultConstraints();
    picks.only({"vehicleCapacityCost", "maxEndTimeCost", "vehicleMaxEndTimeCost",
                "unassignedVisitsCost", "travelTimeCost"});
    return picks;
}

// Whether the default assembly's search on `plan` runs on a fused calculator.
bool fusesDefault(VehicleRoutePlan plan) {
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(plan);
    return fuse(calculator, plan) != nullptr;
}

Score scoreWith(DecomposedCalculator& calculator, VehicleRoutePlan& plan) {
    calculator.rebuild(plan);
    return fromEngineScore(calculator.score());
}

// Spreads every visit over the vehicles at random; `poolRate` of them go to
// the unassigned pool list and another `poolRate` into no list at all.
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

// -------------------------------------------------------------------------
// (a) The core five as components == ScoreCalculator::score, the full
// recompute the tests hold them to.
// -------------------------------------------------------------------------
void verifyAssemblyParity() {
    std::printf("== (a) The core five == ScoreCalculator::score ==\n");
    VehicleRoutePlan plan = buildRandomInstance(40, 5, /*seed=*/11);

    DecomposedCalculator calculator;
    coreFive().into(calculator);

    std::mt19937_64 rng(99);
    int mismatches = 0;
    const int rounds = 300;
    for (int round = 0; round < rounds; ++round) {
        randomizeRoutes(plan, rng, /*poolRate=*/0.10);
        const Score plugin = scoreWith(calculator, plan);
        const Score monolithic = ScoreCalculator::score(plan);
        if (!(plugin == monolithic)) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @round %d: plugin=%s monolithic=%s\n", round,
                            plugin.str().c_str(), monolithic.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(rounds) + " random route layouts score identically");
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (b) Incremental score == full recompute across a random walk of sequence
// mutations, driven through the Editor.
// -------------------------------------------------------------------------
void verifyIncremental() {
    std::printf("== (b) Plugin incremental == full recompute ==\n");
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
        const Score full = ScoreCalculator::score(plan);
        if (!(incremental == full)) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0,
          std::to_string(steps) + " random list moves, incremental == full recompute");
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (c) Each component in isolation carries exactly its own level.
// -------------------------------------------------------------------------
void verifyPartialAssemblies() {
    std::printf("== (c) Single-component assemblies ==\n");
    VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/21);
    std::mt19937_64 rng(5);
    randomizeRoutes(plan, rng, /*poolRate=*/0.15);
    const Score full = ScoreCalculator::score(plan);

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

// -------------------------------------------------------------------------
// (d) Metadata overrides.
// -------------------------------------------------------------------------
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

// -------------------------------------------------------------------------
// (e) constraint_totals(): the per-constraint breakdown adds up.
// -------------------------------------------------------------------------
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

    // A medium total is in medium units (not multiplied by the fold), so it
    // is folded here the way the calculator folds its medium accumulator.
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

// -------------------------------------------------------------------------
// (f) ScoreChecks::Full solve on the plugin path.
// -------------------------------------------------------------------------
void verifyFullAssertSolve() {
    std::printf("== (f) FULL_ASSERT plugin solve ==\n");
    VehicleRoutePlan plan = buildRandomInstance(25, 4, /*seed=*/9);
    plan.rebuildUnassignedPool();

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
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
        std::printf("  ScoreCorruptionError: %s\n", e.what());
    }
    check(!corrupted, "2s FULL_ASSERT plugin solve without score corruption");
    if (!corrupted) {
        const Score recomputed = ScoreCalculator::score(plan);
        check(plan.score == recomputed, "plugin-reported score == monolithic full recompute");
    }
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (g) Move previews on the plugin path. The decomposed calculator serves
// them generically (candidate contents re-costed per component), and the one
// global in the default set answers through its preview contract. The demo
// plan has morning/afternoon windows that open after departure, i.e. it is a
// waiting plan: the core calculator times it from the time-window segments,
// the assembly re-costs it, and both must match the applied score.
// -------------------------------------------------------------------------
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
        // Every optional policy on, at a weight that makes it bite, so the
        // preview re-costs the full component set.
        DecomposedCalculator calculator;
        ConstraintAssembly assembly = defaultConstraints();
        for (Vehicle& vehicle : plan.vehicles) {
            vehicle.maxStops = 6;
            vehicle.maxTravelTime = 3 * 3600;
            vehicle.fixedCost = 1000;
        }
        assembly.into(calculator);
        optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);
        const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                editor, calculator, /*seed=*/6, /*trials=*/2000);
        check(parity.all_equal() && parity.previewed > 500 && parity.declined == 0,
              "assembly with route policies: every preview equal to the applied score");
        for (Vehicle& vehicle : plan.vehicles) {
            vehicle.maxStops = 0;
            vehicle.maxTravelTime = 0;
            vehicle.fixedCost = 0;
        }
    }
    {
        // Two profiles (every other vehicle on a slower, non-metric matrix
        // with distances of its own), routes that end at another vehicle's
        // depot, and the distance objective weighed in: a run moved between
        // profiles is re-added in the receiving profile by the shared sums.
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
        // Time-window segments: the plan checked to have one window per visit
        // (oneWindowEach), windows that open after departure at random and
        // close soon after, vehicle end times that bite, staggered
        // departures, round trips and a second profile. maxEndTimeCost and
        // vehicleMaxEndTimeCost time each candidate route from the segments
        // of its pieces (vrp::timeRoute), walking a late piece
        // only until it rejoins its own schedule, and the unset route
        // policies answer 0 without the route written out.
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

        // Lateness curves on the same plan: the sum of squared late minutes
        // (soft), a fixed charge per late visit (hard), cubes and an
        // exponential. Every
        // term of a vehicle is the shared sums', so each preview prices a
        // vehicle in one call that adds the curves up in the timing pass of
        // the candidate route. A fifth curve, past LateCurves::kMax, walks
        // the written-out route instead and takes the other units' terms to
        // the general path. The third run adds visit groups (a global that
        // is not a unit's part, so a preview opens a pass and the candidate
        // slots are used) and, in place of the exponential, a hard curve
        // whose sums leave the exact range,
        // so that a route declines its one-call price and is priced
        // component by component. All must equal the applied score.
        // The fourth run opens every window at midnight, so that no route
        // waits: the sums settle a route on time (and the vehicles' deadlines)
        // without timing it, and a late one is timed on demand. The fifth
        // gives up one window per visit, so no route is timed from segments
        // and every curve walks the written-out route.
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
                // Switched off: takes no curve slot, so the four below are
                // all previewed from the sums.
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
                // An exponential, capped so that it stays in range.
                curved.emplace<LateCurveCost>(
                        "expLateCost",
                        [](std::int64_t m) -> std::int64_t {
                            const double capped =
                                    static_cast<double>(std::min<std::int64_t>(m, 600));
                            return std::llround(100.0 * (std::exp(capped / 60.0) - 1.0));
                        },
                        0.01, optimaru::Level::Soft);
            } else {
                // In its place (four curves, all previewed from the sums):
                const std::int64_t charge = std::int64_t{1}
                                            << 47;  // one late visit is past the range
                curved.emplace<LateCurveCost>(
                        "hugeLateCharge", [charge](std::int64_t) { return charge; }, 64.0,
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
        // Profile visits: three entries, one vehicle on none, forbidden and
        // preferred visits spread over the routes. The two components answer
        // from their tables, reading the pieces in place.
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

        // A FULL_ASSERT solve on them keeps every forbidden visit off its vehicle.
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
        // Visit groups with an order inside them: the group global answers
        // through its preview contract, the order component by re-costing the
        // candidate route.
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

// -------------------------------------------------------------------------
// (h) The time limit holds. A preview on the plugin path re-costs the
// candidate routes per component, so the iterated local search's first
// descent over a large plan is seconds of work; the strategies consult the
// termination between batches of evaluations, so a 1-second solve must end
// close to 1 second rather than when the descent happens to finish.
// -------------------------------------------------------------------------
// -------------------------------------------------------------------------
// (i) Piecewise previews by hand: the four summed components answer from
// the shared route sums for a candidate route pieced together from forward,
// reversed, pool and detached pieces, and agree with cost() on the same
// route written out; the lateness component declines exactly when the sums
// cannot settle it (a route that may run late, a plan with waiting); an
// assembly whose only summed component is the global previews correctly.
// -------------------------------------------------------------------------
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
    // 11 is in no list at all (the detached element of a repair's insert).
    const int pool = static_cast<int>(plan.vehicles.size());

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(plan);

    // Vehicle 0 would hold: its own [0,2) forward, vehicle 1's [1,4) reversed,
    // pool visit 9, the detached visit 11, then its own [3,5).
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
        const double walked = c->cost(plan, 0, written);
        check(answered && piecewise == walked,
              c->name + ": piecewise answer equals cost() of the written-out route");
        ++compared;
    }
    // The three summed components, visitOrderCost, backhaulOrderCost and the
    // two profile visit components: this plan states no order, no backhauls
    // and no profile visits, so their answer is 0 for any candidate route. vehicleMaxEndTimeCost
    // and the five route policies with a limit: no vehicle sets one, so theirs is 0 too.
    // vehicleFixedCost: the fixed cost of a route that holds a visit.
    check(compared == 14,
          "the three summed unit components, visitOrderCost, backhaulOrderCost, the two profile "
          "visit components, vehicleMaxEndTimeCost, the five limits and vehicleFixedCost "
          "compared");
    // The pool as a unit: every summed component costs it 0 from pieces too.
    for (const auto& c : constraints) {
        if (!c->supports_piecewise_preview()) continue;
        double piecewise = -1.0;
        check(c->piecewise_cost(plan, pool, pieces, 5, piecewise) && piecewise == 0.0,
              c->name + ": the pool costs nothing");
    }
    // The globals. visitGroupCost: this plan groups nothing, so its answer is
    // 0 whatever vehicle 0 holds. unassignedVisitsCost: the unrouted penalty
    // with vehicle 0 holding the pieces.
    for (const auto& g : calculator.global_constraint_list()) {
        if (!g->supports_piecewise_preview()) continue;
        std::vector<int> members1 = plan.vehicles[1].visitIndices;
        const optimaru::PreviewedUnit changes[1] = {{0, &written, pieces, 5}};
        double piecewise = -1.0;
        const bool answered = g->piecewise_preview_cost(plan, changes, 1, piecewise);
        if (g->name == "visitGroupCost") {
            check(answered && piecewise == 0.0,
                  g->name + ": a plan without groups answers 0 from pieces");
            continue;
        }
        std::int64_t expected = 0;
        for (const Visit& visit : plan.visits) expected += visit.unassignedPenalty();
        for (int v : written)
            expected -= plan.visits[static_cast<std::size_t>(v)].unassignedPenalty();
        for (int v : members1)
            expected -= plan.visits[static_cast<std::size_t>(v)].unassignedPenalty();
        check(answered && piecewise == static_cast<double>(expected),
              g->name + ": piecewise answer equals the hand-counted unrouted penalty");
    }

    // Lateness on a plan not checked for one window per visit
    // (oneWindowEach false): a deadline the candidate route cannot meet is
    // declined, not answered; cost() on the written-out route then reports
    // the minutes.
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

    // The same plan checked for one window per visit: the time-window
    // segments answer the late and the waiting candidate route exactly, and
    // vehicleMaxEndTimeCost its end, for every piece kind (forward, reversed,
    // pool, detached).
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

        // A late piece that rejoins its list's own schedule: the detached
        // visit 11 first delays vehicle 0's own [0,5), whose first visit is
        // then late, until the wait at visit 2 absorbs the delay; from visit 3
        // on the arrivals are the list's own, and the late minutes of visit 4
        // come from the list's prefix (timeRoute's shortcut) instead of a walk.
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

    // An assembly whose only summed component is the global: its reset() is
    // what prepares the shared sums, and the previews still agree.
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
    // The construction heuristic runs before the clock-reading phase and is
    // not what this test is about: time from its result (the first best).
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
    // Generous for a loaded CI runner; without the termination check a 1 s
    // X-n895 solve on this path ran for 4.6 s.
    check(seconds < 2.5, "a 1 s plugin-path solve ends within 2.5 s");
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (j) Raw costs by hand: one positive and one zero case per component.
// -------------------------------------------------------------------------
// Four visits, two vehicles, an explicit driving matrix of 100 s per index
// step (location k at longitude 0.001 * k on the equator, home = location 0):
// visit k sits at location k + 1, demand 3, 60 s of service, window [0, 24 h],
// the automatic unassigned penalty (60 s -> 1 minute). Vehicles of capacity
// 10 leave at 0 with open routes. With vehicle 0 on visits 0 1 2 3 the
// arrivals are 100, 260, 420, 580, the route ends at 640 and drives 400 s.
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

// Vehicle 0 serves visits 0 1 2 3; vehicle 1 and the pool are empty.
VehicleRoutePlan handRouted() {
    VehicleRoutePlan plan = buildHandInstance();
    plan.vehicles[0].visitIndices = {0, 1, 2, 3};
    return plan;
}

// The raw per-unit costs (vehicle 0, vehicle 1, pool; one entry for the
// global) of one registry name, read off the default assembly.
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

bool near(const std::vector<double>& got, const std::vector<double>& want) {
    if (got.size() != want.size()) return false;
    for (std::size_t i = 0; i < got.size(); ++i)
        if (std::fabs(got[i] - want[i]) > 1e-6 * std::max(1.0, std::fabs(want[i]))) return false;
    return true;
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
    // On the equator the haversine distance is R * dLongitude (radians), and
    // the equirectangular projection keeps the visits on one line.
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
    // The same 4 legs of 100 m; Vehicle::unitDistanceCost prices each meter.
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
    // A break of [0, 100] on a vehicle that leaves at 200 starts at 200: 100 s
    // late, 2 minutes. With latestStart 200 it is on time.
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
    // Visit 2 (arrival 420, 60 s of service) with windows [0, 300] and
    // [350, 400] meets neither: 80 s past the last, 2 minutes. With [500,
    // 1000] as the second window it waits for that one: on time.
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
    // Visits 2 and 3 unrouted: 1 automatic minute + 90 explicit minutes.
    byHand("unassignedVisitsCost",
           [](VehicleRoutePlan& p) {
               p.vehicles[0].visitIndices = {0, 1};
               p.visits[3].unassignedPenaltyMinutes = 90;
           },
           {91.0}, keep, {0.0});
    // Visits 0, 1 and 2 are one group: visit 2 rides vehicle 1 while the other
    // two ride vehicle 0, so one of the three is apart. All on vehicle 0, or
    // all waiting, the group is whole.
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
    // Two of the group ride and one waits: one apart again. Spread over two
    // vehicles and the pool: two apart.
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
    // Visit 0 comes after visits 1 and 2 of its group. On the route 0 1 2 3
    // it is served before both: two pairs the wrong way round. On 1 2 0 3
    // none; with visit 2 on the other vehicle only the pair (1, 0) is on this
    // route, and it is the wrong way round.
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

// -------------------------------------------------------------------------
// (k) The catalog read off the default assembly == the components' constants.
// -------------------------------------------------------------------------
template <typename Component>
bool rowIs(const optimaru::ConstraintInfo& row, const char* name, optimaru::Level level,
           double weight, bool is_global) {
    return row.name == name && row.default_level == Component::kDefaultLevel &&
           row.default_weight == Component::kDefaultWeight && row.default_level == level &&
           row.default_weight == weight && row.level_flippable && !row.reward &&
           row.is_global == is_global && row.default_enabled == (weight > 0.0);
}

void verifyCatalog() {
    std::printf("== (k) Catalog == component constants ==\n");
    using optimaru::Level;
    const auto rows = defaultConstraints().info();
    check(rows.size() == 22, "22 catalog rows");
    if (rows.size() != 22) return;
    // Unit constraints first, then the globals, in emplace order: the
    // list_constraints() order.
    check(rowIs<VehicleCapacityCost>(rows[0], "vehicleCapacityCost", Level::Hard, 1.0, false) &&
                  rowIs<VehicleCapacitiesCost>(rows[1], "vehicleCapacitiesCost", Level::Hard, 1.0,
                                               false) &&
                  rowIs<MaxEndTimeCost>(rows[2], "maxEndTimeCost", Level::Hard, 1.0, false) &&
                  rowIs<VehicleBreakCost>(rows[3], "vehicleBreakCost", Level::Hard, 1.0, false) &&
                  rowIs<TravelTimeCost>(rows[4], "travelTimeCost", Level::Soft, 1.0, false) &&
                  rowIs<TravelDistanceCost>(rows[5], "travelDistanceCost", Level::Soft, 0.0,
                                            false) &&
                  rowIs<MaxTravelTimeCost>(rows[6], "maxTravelTimeCost", Level::Hard, 1.0, false) &&
                  rowIs<MaxRouteDurationCost>(rows[7], "maxRouteDurationCost", Level::Hard, 1.0,
                                              false) &&
                  rowIs<VehicleMaxEndTimeCost>(rows[8], "vehicleMaxEndTimeCost", Level::Hard, 1.0,
                                               false) &&
                  rowIs<MaxStopsCost>(rows[9], "maxStopsCost", Level::Hard, 1.0, false) &&
                  rowIs<MaxRouteRadiusCost>(rows[10], "maxRouteRadiusCost", Level::Hard, 1.0,
                                            false) &&
                  rowIs<EnclosingCircleRadiusCost>(rows[11], "enclosingCircleRadiusCost",
                                                   Level::Soft, 0.0, false) &&
                  rowIs<MinCapacityUtilizationCost>(rows[12], "minCapacityUtilizationCost",
                                                    Level::Soft, 1.0, false) &&
                  rowIs<RouteDurationCost>(rows[13], "routeDurationCost", Level::Soft, 0.0,
                                           false) &&
                  rowIs<LatencyCost>(rows[14], "latencyCost", Level::Soft, 0.0, false) &&
                  rowIs<VehicleFixedCost>(rows[15], "vehicleFixedCost", Level::Soft, 1.0, false) &&
                  rowIs<VisitOrderCost>(rows[16], "visitOrderCost", Level::Hard, 1000.0, false) &&
                  rowIs<BackhaulOrderCost>(rows[17], "backhaulOrderCost", Level::Hard, 1000.0,
                                           false) &&
                  rowIs<ProfileForbiddenVisitCost>(rows[18], "profileForbiddenVisitCost",
                                                   Level::Hard, 1000.0, false) &&
                  rowIs<ProfilePreferredVisitCost>(rows[19], "profilePreferredVisitCost",
                                                   Level::Soft, 600.0, false) &&
                  rowIs<VisitGroupCost>(rows[20], "visitGroupCost", Level::Hard, 1000.0, true) &&
                  rowIs<UnassignedVisitsCost>(rows[21], "unassignedVisitsCost", Level::Medium, 1.0,
                                              true),
          "info() == the components' kDefaultWeight / kDefaultLevel");
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (l) The medium level: unassignedVisitsCost.
// -------------------------------------------------------------------------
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
    // Vehicle 0 serves visits 0 and 1; visits 2 and 3 are dropped: 2 medium
    // minutes, 200 s of driving.
    VehicleRoutePlan plan = buildHandInstance();
    plan.vehicles[0].visitIndices = {0, 1};
    plan.rebuildUnassignedPool();
    const Score monolithic = ScoreCalculator::score(plan);
    check(monolithic.hard == 0 && monolithic.medium == -2 && monolithic.soft == -200,
          "the hand plan drops 2 medium minutes");

    {
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        calculator.rebuild(plan);
        const optimaru::Score engine = calculator.score();
        check(engine.hard == 0 && engine.soft == -200.0 - 2.0 * static_cast<double>(kMediumUnit),
              "default: medium folded into soft x 10^9");
        check(engine.hard == toEngineScore(monolithic).hard &&
                      engine.soft == toEngineScore(monolithic).soft,
              "default: the fold equals the monolithic Score adapter");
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

// Incremental == full recompute and every move preview == the applied score
// with the medium term overridden: a random walk of list moves through the
// Editor protocol, then the preview harness on the same assembly. The
// sequence-shape domain previews through the global's piecewise contract, so this is
// the path a medium term takes in the engine's move evaluation.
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

// -------------------------------------------------------------------------
// (m) on_new_best on the plugin path reports the levels plan.score reports.
// -------------------------------------------------------------------------
// With travelTimeCost at weight 10^7 the soft total passes 10^9, which a
// decoded fold would split into medium + (soft mod 10^9). The last new best
// is the returned solution, so its report must equal plan.score exactly.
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
    // Folded back, the reports are the engine's successive bests: strictly
    // improving in its (hard, soft) order.
    bool improving = true;
    for (std::size_t i = 1; i < reports.size(); ++i)
        improving = improving && toEngineScore(reports[i - 1]) < toEngineScore(reports[i]);
    check(improving, std::to_string(reports.size()) +
                             " reports, strictly improving once folded into the engine score");
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (n) Repeated components and offsets. A repeat is a fresh copy of a
// default component (another defaultConstraints(), the one name kept, its
// knobs re-stated) appended with add_instances(), as the Python bindings
// build it from a pick list.
// -------------------------------------------------------------------------
ConstraintAssembly copyOf(const std::string& name) {
    ConstraintAssembly copy = defaultConstraints();
    copy.only({name});
    return copy;
}

// The hand instance with a third vehicle: vehicle 0 (capacity 4) on visits
// 0 1 drives 200 s and carries 6 (2 over), vehicle 1 on visit 3 drives
// 400 s, vehicle 2 stays idle, visit 2 waits in the pool with 5 penalty
// minutes. Raw per unit (3 vehicles, pool): travel [200, 400, 0, 0],
// capacity [2, 0, 0, 0]; unassigned total 5.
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

// Every shaped flavour at once, on a unit constraint answering piecewise
// (travel, capacity), one that does not (latency, maxEndTime) and the global.
ConstraintAssembly repeatedAssembly() {
    ConstraintAssembly assembly = defaultConstraints();
    assembly.offset("travelTimeCost", 3000.0).clip("travelTimeCost", false);
    assembly.offset("unassignedVisitsCost", 1.0);
    assembly.add_instances(std::move(copyOf("travelTimeCost")
                                             .weight("travelTimeCost", 0.001)
                                             .exponent("travelTimeCost", 2.0)
                                             .offset("travelTimeCost", 2000.0)));
    // The literal capacity copy sits on soft: hard refuses the literal
    // formula with an offset (hard 0 must mean no violation).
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
        // Threshold at 300 s: only vehicle 1's 400 - 300 = 100 counts.
        check(levelsOf(copyOf("travelTimeCost").offset("travelTimeCost", 300.0), repeatInstance())
                              .soft == -100.0,
              "threshold offset 300: 100");
        // Literal: (200 - 300) + (400 - 300) + (0 - 300) = -300, the idle
        // vehicle included and the pool not (it would make -600).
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
        // The literal capacity pick on soft: (2 - 2.5) + (0 - 2.5) x 2 =
        // -5.5, the idle vehicle included: +5.5 soft (not rounded).
        const auto literal = levelsOf(copyOf("vehicleCapacityCost")
                                              .soft("vehicleCapacityCost")
                                              .offset("vehicleCapacityCost", 2.5)
                                              .clip("vehicleCapacityCost", false),
                                      repeatInstance());
        check(literal.hard == 0 && literal.soft == 5.5,
              "capacity literal offset 2.5 on soft: -0.5 - 2.5 - 2.5 -> +5.5 soft");
        // A hard threshold pick rounds per vehicle: travel moved to hard at
        // weight 0.005 beyond 100 s: llround(0.5) + llround(1.5) = 3 (a
        // rounded total would give 2).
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
        // On a level that counts toward the hard score the literal formula
        // with an offset is refused at reset, whichever sign and setter
        // order: +2.5 would reward the vehicles below it (+7 hard, so one
        // vehicle's spare capacity would cancel another's overload), -2.5
        // would charge three vehicles that hold no violation. Medium folds
        // into soft here, so it keeps the literal formula.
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
            std::printf("  ScoreCorruptionError: %s\n", e.what());
        }
        check(!corrupted, "2s FULL_ASSERT solve with repeated, shifted components");
        // plan.score rounds each level on its own (the fractional weights
        // leave fractions), exactly as the solver's levelScore does.
        const auto levels = levelsWith(repeatedAssembly(), plan);
        check(!corrupted && plan.score.hard == levels.hard &&
                      plan.score.medium == optimaru::round_score_level(levels.medium, "medium") &&
                      plan.score.soft == optimaru::round_score_level(levels.soft, "soft"),
              "the reported levels == a fresh recompute of the same assembly");
    }
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (o) Negative thresholds. The threshold with an offset < 0 is a fixed
// charge per vehicle with a non-zero raw cost: it jumps at 0, so a raw cost
// that should be 0 must be exactly 0 on every path. The enclosing radius is
// real-valued (meters); the travel and route times are whole seconds; the
// capacity threshold sits on hard. The calculator previews these instances
// through cost() on the written-out route (never the shared sums) and costs
// every applied route with cost(), so previews, the incremental score and a
// fresh recompute agree; the last on_new_best report (the incremental score of
// the best solution) is plan.score (a fresh recompute of it).
// -------------------------------------------------------------------------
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
            std::printf("  ScoreCorruptionError: %s\n", e.what());
        }
        check(!corrupted, "2s FULL_ASSERT solve with negative thresholds");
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

// -------------------------------------------------------------------------
// (p) Time windows, breaks and capacity dimensions.
// -------------------------------------------------------------------------
// The derived arrivals and break starts of vehicle 0 after calculateScore.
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
    // Without breaks the hand route arrives at 100, 260, 420, 580 and ends at 640.
    {
        // A break of [200, 300] cannot wait for visit 1 (it would start at 320,
        // too late), so it goes before the drive to visit 1: the vehicle waits
        // at visit 0 from 160 to 200, rests until 250 and every later arrival
        // moves by 90 s.
        VehicleRoutePlan plan = handRouted();
        plan.vehicles[0].breaks = {Break{200, 300, 50}};
        const Timed timed = timedRoute(plan);
        check(timed.arrivals == std::vector<Seconds>{100, 350, 510, 670} && timed.end == 730,
              "a break before driving moves the later arrivals");
        check(timed.breakStarts == std::vector<Seconds>{200} &&
                      timed.breakPositions == std::vector<int>{1},
              "the break starts at its earliest start, after visit 0");
        check(rawCosts(plan, "vehicleBreakCost")[0] == 0.0, "a break in its window costs 0");
        check(plan.hasBreaks() && !fusesDefault(plan),
              "a plan with breaks is searched on the assembly itself");
    }
    {
        // Visit 2 opens at 600 and is reached at 420: a 100 s break from 430
        // fits in the wait, so nothing moves.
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
        // A break of [600, 700] can always wait until the route ends at 640:
        // taken after the last visit, it moves the end to 700. One whose
        // earliest start is at the end or later is not taken.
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
        // Two windows: arrival 420 + 60 s misses [0, 300], so service waits
        // for 500; visit 3 is reached at 660.
        VehicleRoutePlan plan = handRouted();
        plan.visits[2].timeWindows = {{0, 300}, {500, 1000}};
        const Timed timed = timedRoute(plan);
        check(timed.arrivals == std::vector<Seconds>{100, 260, 420, 660},
              "service waits for the next window");
        check(plan.hasTimeWindows() && !fusesDefault(plan),
              "a plan with several windows is searched on the assembly itself");
        VehicleRoutePlan scored = plan;
        calculateScore(scored);
        check(scored.visits[2].minStartTime == 0 && scored.visits[2].maxEndTime == 1000,
              "the windows set min and max");
        VehicleRoutePlan one = handRouted();
        one.visits[2].timeWindows = {{0, 24 * 3600}};
        check(fusesDefault(one), "one window: the search is fused");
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
        // A solve of all three under ScoreChecks::Full: every preview and every
        // incremental score against a fresh recompute.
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
        config.seed = 5;
        config.score_checks = optimaru::ScoreChecks::Full;
        bool corrupted = false;
        try {
            Solver(config).solve(plan);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        check(!corrupted, "2s FULL_ASSERT solve with windows, breaks and dimensions");
        VehicleRoutePlan again = plan;
        check(calculateScore(again) == plan.score, "plan.score == calculateScore");
    }
    std::printf("\n");
}

void verifyPickups() {
    std::printf("== (q) Loads picked up on the route ==\n");
    // Hand route 0 1 2 3, demand 3 each. Visit 3's load is picked up at visit
    // 1: 9 on board from the depot (visits 0 1 2), then 6, 3 + 3, 3, 0.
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
        check(plan.hasPickups() && !fusesDefault(plan),
              "a plan with pickups is searched on the assembly itself");
        plan.vehicles[0].capacity = 9;
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 0.0, "a peak at the capacity costs 0");
        // Picked up at visit 0 instead: 9 from the depot (visits 0 1 2), then
        // 6 + 3 after visit 0, 6, 3, 0: still 9.
        plan.visits[0].groupIndex = 0;
        plan.visits[3].afterVisitIndices = {0, 1};
        plan.visits[3].pickupVisitIndex = 0;
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 0.0, "picked up at the first visit");
    }
    {
        // Dimensions: demands (2, 30) each; visit 3 picked up at visit 1:
        // peaks 6 and 90 against (5, 100) -> 1.
        VehicleRoutePlan plan = handRouted();
        pair(plan);
        for (Vehicle& vehicle : plan.vehicles) vehicle.capacities = {5, 100};
        for (Visit& visit : plan.visits) visit.demands = {2, 30};
        check(rawCosts(plan, "vehicleCapacitiesCost") == std::vector<double>{1.0, 0.0, 0.0},
              "the peak in every dimension");
    }
    {
        // Visit 3 before its pickup: loaded at the depot, 12 against 10.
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
        config.seed = 7;
        config.score_checks = optimaru::ScoreChecks::Full;
        bool corrupted = false;
        try {
            Solver(config).solve(plan);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        check(!corrupted, "2s FULL_ASSERT solve with pickups");
        VehicleRoutePlan again = plan;
        check(calculateScore(again) == plan.score, "plan.score == calculateScore with pickups");
    }
    std::printf("\n");
}

// A reload stop at the hand instance's depot (location 0), appended to the
// plan's visits; returns its index.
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
        // Hand route 0 1 2 3, demand 3 each against 10: 12 in one trip, two over.
        VehicleRoutePlan plan = handRouted();
        const int reload = addReload(plan);
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 2.0, "one trip holds the summed demand");
        check(plan.hasReloads() && !fusesDefault(plan),
              "a plan with reload stops is searched on the assembly itself");
        // 0 1 r 2 3: 6, then 6.
        plan.vehicles[0].visitIndices = {0, 1, reload, 2, 3};
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 0.0, "each trip holds its own load");
        plan.vehicles[0].capacity = 5;
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 1.0, "the charge is the largest trip's");
        // Extra dimension (2 each against 3): 4 per trip, one over.
        for (Vehicle& vehicle : plan.vehicles) vehicle.capacities = {3};
        for (int k = 0; k < 4; ++k) plan.visits[static_cast<std::size_t>(k)].demands = {2};
        check(rawCosts(plan, "vehicleCapacitiesCost")[0] == 1.0, "per trip in every dimension");
    }
    {
        // Visit 3's load (3) picked up at visit 1 rides past the reload stop:
        // 0 1 r 2 3 carries 6, 3 + 3, then 3 + 3 (visit 2), 3, 0.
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
        // Two reload stops at every depot, tight capacities.
        VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/29);
        for (Vehicle& vehicle : plan.vehicles) vehicle.capacity = 12;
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
        config.seed = 7;
        config.score_checks = optimaru::ScoreChecks::Full;
        bool corrupted = false;
        try {
            Solver(config).solve(plan);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        check(!corrupted, "2s FULL_ASSERT solve with reload stops");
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
        // Hand route 0 1 2 3, demand 3 each against 10. Visits 2 and 3
        // become backhauls: the vehicle leaves with 6, drops to 0, then
        // collects 3 and 3: peak 6.
        VehicleRoutePlan plan = handRouted();
        plan.visits[2].backhaul = true;
        plan.visits[3].backhaul = true;
        check(plan.hasBackhauls() && !fusesDefault(plan),
              "a plan with backhauls is searched on the assembly itself");
        plan.vehicles[0].capacity = 5;
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 1.0, "deliveries first: peak 6");
        // 2 0 3 1: leaves with 6, collects 3 (9), drops 3 (6), collects 3
        // (9), drops 3 (6): peak 9.
        plan.vehicles[0].visitIndices = {2, 0, 3, 1};
        check(rawCosts(plan, "vehicleCapacityCost")[0] == 4.0, "backhauls first: peak 9");
        // A reload stop unloads what was collected: 2 0 r 3 1 carries 3
        // (visit 0), 6, 3, then 3 (visit 1), 6, 3: peak 6.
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
        // A pickup-and-delivery pair (1 -> 3) is free on a rear-loaded vehicle.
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
        // A rear-loaded fleet, every third visit a backhaul.
        VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/31);
        for (std::size_t k = 0; k < plan.visits.size(); k += 3) plan.visits[k].backhaul = true;
        for (Vehicle& vehicle : plan.vehicles) vehicle.backhaulsLast = true;
        Solver::Config config;
        config.time_limit = std::chrono::seconds(2);
        config.seed = 7;
        config.score_checks = optimaru::ScoreChecks::Full;
        bool corrupted = false;
        try {
            Solver(config).solve(plan);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        check(!corrupted, "2s FULL_ASSERT solve with backhauls");
        VehicleRoutePlan again = plan;
        check(calculateScore(again) == plan.score, "plan.score == calculateScore with backhauls");
        check(plan.score.hard == 0, "every rear-loaded route serves its backhauls last");
    }
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (t) Vehicle::maxEndTime is scored by the monolithic calculators too.
// -------------------------------------------------------------------------
// `kind` 0: no visit waits (every window open from the start), the prefix-sum
// path; 1: windows that open after departure, the time-window segment path
// (oneWindowEach); 2: as 1 on two profiles, with a route that ends at another
// vehicle's depot; 3: as 1 without oneWindowEach, so every preview walks.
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
        // No deadline on the first vehicle; one before its departure on the
        // last, so it is late even idle; tight ones on the others.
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
    std::printf("== (t) Vehicle::maxEndTime on CoreCalculator ==\n");
    static const char* const kNames[] = {"no waiting", "waiting, time-window segments",
                                         "two profiles", "waiting, walked"};
    for (int kind = 0; kind < 4; ++kind) {
        VehicleRoutePlan plan = deadlinePlan(kind);
        DecomposedCalculator assembly;
        coreFive().into(assembly);
        CoreCalculator incremental;
        std::mt19937_64 rng(static_cast<std::uint64_t>(70 + kind));
        int mismatches = 0;
        bool bites = false;
        for (int round = 0; round < 200; ++round) {
            randomizeRoutes(plan, rng, /*poolRate=*/0.10);
            if (round % 10 == 0) plan.vehicles[2].visitIndices.clear();  // an idle deadline
            plan.rebuildUnassignedPool();
            const Score plugin = scoreWith(assembly, plan);
            incremental.rebuild(plan);
            const Score fast = currentScore(incremental);
            const Score full = ScoreCalculator::score(plan);
            if (!(plugin == full) || !(fast == full)) {
                if (++mismatches <= 3) {
                    std::printf("  MISMATCH @round %d: plugin=%s full=%s incremental=%s\n", round,
                                plugin.str().c_str(), full.str().c_str(), fast.str().c_str());
                }
            }
            // The deadlines bite: the same layout without them scores higher.
            VehicleRoutePlan none = plan;
            for (Vehicle& vehicle : none.vehicles) vehicle.maxEndTime = 0;
            bites = bites || ScoreCalculator::score(none).hard > full.hard;
        }
        check(mismatches == 0,
              std::string(kNames[kind]) +
                      ": assembly == full recompute == incremental on 200 layouts");
        check(bites, std::string(kNames[kind]) + ": the vehicles' deadlines are charged");

        // Incremental == full along a random walk, and every preview == the
        // applied score.
        plan.rebuildUnassignedPool();
        CoreCalculator walker;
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
            if (!(fromEngineScore(editor.score()) == ScoreCalculator::score(plan)))
                ++walkMismatches;
        }
        check(walkMismatches == 0,
              std::string(kNames[kind]) + ": incremental == full over 600 random list moves");
        const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                editor, walker, /*seed=*/static_cast<std::uint64_t>(29 + kind), /*trials=*/3000);
        check(parity.all_equal() && parity.previewed > 1000 && parity.declined == 0,
              std::string(kNames[kind]) + ": every preview served and equal to the applied score");
    }

    // A whole solve(plan) under ScoreChecks::Full (every preview and step
    // checked against the full recompute) ends on the assembly's score.
    for (int kind : {0, 1, 2}) {
        VehicleRoutePlan plan = deadlinePlan(kind);
        for (Vehicle& vehicle : plan.vehicles) vehicle.visitIndices.clear();
        Solver::Config config;
        config.time_limit = std::chrono::milliseconds(1500);
        config.seed = 5;
        config.score_checks = optimaru::ScoreChecks::Full;
        bool corrupted = false;
        try {
            Solver(config).solve(plan);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreCorruptionError: %s\n", e.what());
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

// -------------------------------------------------------------------------
// (u) Alike vehicles. The moves into an empty vehicle try one vehicle of each
// kind (SolutionTraits::lists_alike) only while the objective scores alike
// vehicles alike; a constraint that tells them apart (here: by index, as a
// zone or a skill table would) keeps every empty vehicle in reach.
// -------------------------------------------------------------------------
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

// lists_alike compares Vehicle field by field, so a field it does not know of
// would let vehicles that differ in it count as alike, and the moves into an
// empty vehicle would skip the rest unseen. A new field stops the build here:
// compare it in lists_alike when a constraint reads it, then raise the count. A
// member that is itself an aggregate held by value (a Break, a std::array) takes
// several initializers through brace elision, so the count would jump by more
// than one; it still fails, which is the point.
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

    CoreCalculator monolith;
    check(monolith.alike_lists_score_alike(), "the core path scores alike vehicles alike");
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
    // vehicle of each kind when grouped, every one when not; and moving a visit into any empty
    // vehicle of one kind previews the same score, on the core path and on the assembly.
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
    CoreCalculator core;
    core.rebuild(mixed);
    DecomposedCalculator assembly;
    addDefaultConstraints(assembly);
    assembly.rebuild(mixed);
    bool same = true;
    for (int p = 0; p < 4; ++p) {
        for (optimaru::Objective<VehicleRoutePlan>* objective :
             {static_cast<optimaru::Objective<VehicleRoutePlan>*>(&core),
              static_cast<optimaru::Objective<VehicleRoutePlan>*>(&assembly)}) {
            optimaru::Score a, b, c, d;
            const bool served = objective->preview_segment_move(0, p, 1, 1, 0, a) &&
                                objective->preview_segment_move(0, p, 1, 2, 0, b) &&
                                objective->preview_segment_move(0, p, 1, 3, 0, c) &&
                                objective->preview_segment_move(0, p, 1, 5, 0, d);
            same = same && served && a == b && c == d;
        }
    }
    check(same, "a visit previews the same score in every empty vehicle of its kind");

    // A per-vehicle limit leaves the vehicles without it out of its evaluated scope, but not
    // with a literal offset, and constraint_costs() lists every vehicle either way.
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

    // A constraint that reads something the plan lacks leaves every vehicle out, and a reset on a
    // plan that has it brings them back: its flag is set before the scope is built from it.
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
        // backhaulOrderCost: no vehicle without a backhaul in the plan, then only the
        // rear-loaded vehicles once one visit is a backhaul.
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
        // The profile visit lists. No vehicle while no entry lists a visit. Once vehicle 0's
        // entry lists one: only vehicle 0 for the forbidden visits (a vehicle whose entry
        // forbids nothing costs nothing), every vehicle for the preferred ones (a vehicle
        // without the preference pays for serving a visit another vehicle prefers).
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

// -------------------------------------------------------------------------
// (v) Marking near a change. mark_changed() marks exactly the elements a
// change gave a new predecessor or successor, whatever the move.
// -------------------------------------------------------------------------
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
        const int lists = Descriptor::list_count(plan) - 1;  // not the pool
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
        // Expected: the elements new to their list, and those whose neighbours differ.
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

// -------------------------------------------------------------------------
// (w) Time windows in the nearby lists. timeWindowProximity() adds the least
// wait and the least lateness between two visits to the driving time.
// -------------------------------------------------------------------------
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
    // morning -> afternoon: the earliest arrival after a latest morning
    // service is 900 + 100 + 50 = 1050, 3950 before the afternoon opens.
    check(timeWindowProximity(morning, afternoon, 50.0, 0.5, 1.0) == 50.0 + 0.5 * 3950.0,
          "waiting is weighed");
    // afternoon -> morning: the earliest finish 5100 plus 50 is 4250 past the
    // morning's latest start 900.
    check(timeWindowProximity(afternoon, morning, 50.0, 0.5, 2.0) == 50.0 + 2.0 * 4250.0,
          "lateness is weighed");
    check(timeWindowProximity(morning, overlap, 50.0, 0.5, 1.0) == 50.0,
          "overlapping windows add nothing");
    check(timeWindowProximity(morning, afternoon, 50.0, 0.0, 0.0) == 50.0,
          "both weights 0: the driving time");
    // Either way, the nearer direction: here the wait from the morning (and
    // with an asymmetric matrix, each direction its own leg).
    check(timeWindowProximityEitherWay(afternoon, morning, 70.0, 50.0, 0.5, 2.0) ==
                  50.0 + 0.5 * 3950.0,
          "the nearer of both directions, each with its own leg");
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (x) The candidate slots. Within a preview (preview_pass) RouteSumsContext
// keeps the summary of two candidate routes, so that the components asking
// about one route in turn walk it once; a third, or a question outside a
// preview, is answered afresh. A slot is never served in another pass, so
// a list change between passes is seen.
// -------------------------------------------------------------------------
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

    // A list change before the next preview: the slots are not served again.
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

// -------------------------------------------------------------------------
// (y) The fused assembly. A constraint assembly whose constraints are terms of
// FusedCalculator (fused_calculator.hpp) searches with it: its score equals
// the assembly's under random knobs (weights, levels, exponents, offsets,
// clip, a repeated instance) and route layouts, its previews equal its
// applied score, and an assembly with a constraint it does not compute, or a
// plan it does not read, is not fused.
// -------------------------------------------------------------------------
VehicleRoutePlan fusedPlan(std::mt19937_64& rng, bool profiles) {
    VehicleRoutePlan plan = buildRandomInstance(40, 6, /*seed=*/rng());
    for (Visit& visit : plan.visits) {
        visit.minStartTime = hourMinute(8, 0) + static_cast<Seconds>(rng() % (5 * 3600));
        visit.maxEndTime =
                visit.minStartTime + visit.serviceDuration + static_cast<Seconds>(rng() % 9000);
        visit.demands = {static_cast<int>(rng() % 5), static_cast<int>(rng() % 3)};
        visit.reload = false;
    }
    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        Vehicle& vehicle = plan.vehicles[v];
        vehicle.departureTime = hourMinute(7, 0) + static_cast<Seconds>(600 * v);
        vehicle.maxStops = v % 3 == 0 ? 0 : 3 + static_cast<int>(rng() % 5);
        vehicle.maxTravelTime = v % 2 == 0 ? 0 : 1800 + static_cast<Seconds>(rng() % 3600);
        vehicle.minLoadRatio = v % 4 == 1 ? 0.0 : 0.3;
        vehicle.fixedCost = v % 2 == 0 ? 0.0 : 250.0;
        vehicle.maxEndTime = v % 3 == 2 ? hourMinute(14, 0) : 0;
        vehicle.unitDistanceCost = v % 2 == 0 ? 1.0 : 0.75;
        vehicle.capacities = {12, 6};
        vehicle.maxRouteDuration = v % 3 == 1 ? 4 * 3600 : 0;
        vehicle.profileVisitsIndex = static_cast<int>(v % 3) - 1;  // -1, 0, 1
        vehicle.endLocationIndex = v % 2 == 0 ? vehicle.startLocationIndex : -1;
    }
    plan.profileVisits = {ProfileVisits{{1, 4, 9}, {2, 3, 5, 7}},
                          ProfileVisits{{2, 11}, {9, 12, 20}}};
    if (profiles) {
        Matrix slower = plan.durationMatrices.front();
        for (auto& row : slower)
            for (Seconds& cell : row) cell = cell * 3 / 2 + static_cast<Seconds>(rng() % 300);
        plan.durationMatrices.push_back(std::move(slower));
        plan.distanceMatrices.push_back(plan.distanceMatrices.front());
        for (std::size_t v = 0; v < plan.vehicles.size(); v += 2) plan.vehicles[v].profileIndex = 1;
    }
    checkSchedulesAndLoads(plan);
    return plan;
}

// Random knobs on every constraint FusedCalculator computes, and a second
// instance of maxStopsCost.
ConstraintAssembly knobbedAssembly(std::mt19937_64& rng) {
    static const char* const kNames[] = {"vehicleCapacityCost",
                                         "minCapacityUtilizationCost",
                                         "maxStopsCost",
                                         "vehicleFixedCost",
                                         "travelTimeCost",
                                         "maxTravelTimeCost",
                                         "travelDistanceCost",
                                         "vehicleCapacitiesCost",
                                         "unassignedVisitsCost",
                                         "maxEndTimeCost",
                                         "vehicleMaxEndTimeCost",
                                         "maxRouteDurationCost",
                                         "routeDurationCost",
                                         "latencyCost",
                                         "profileForbiddenVisitCost",
                                         "profilePreferredVisitCost"};
    static const double kWeights[] = {0.0, 0.5, 1.0, 3.0};
    static const double kExponents[] = {1.0, 1.0, 2.0, 0.5};
    static const double kOffsets[] = {0.0, 0.0, 2.5, -1.0};
    ConstraintAssembly assembly = defaultConstraints();
    for (const char* name : kNames) {
        assembly.weight(name, kWeights[rng() % 4]);
        const auto level = static_cast<optimaru::Level>(rng() % 3);
        assembly.level(name, level);
        assembly.exponent(name, kExponents[rng() % 4]);
        const double offset = kOffsets[rng() % 4];
        // A literal offset is refused on the hard level.
        const bool clip = level == optimaru::Level::Hard || rng() % 2 == 0;
        assembly.offset(name, offset).clip(name, clip);
    }
    auto second = std::make_unique<MaxStopsCost>(2.0);
    second->set_level(optimaru::Level::Soft);
    second->set_exponent(2.0);
    second->set_offset(1.0);
    second->set_clip(false);
    assembly.add_instance(std::move(second));
    return assembly;
}

void verifyFusedAssembly() {
    std::printf("== (y) The fused assembly ==\n");
    std::mt19937_64 rng(61);
    int layouts = 0, equal = 0, unfused = 0;
    for (int round = 0; round < 30; ++round) {
        VehicleRoutePlan plan = fusedPlan(rng, round % 2 == 1);
        DecomposedCalculator assembly;
        knobbedAssembly(rng).into(assembly);
        for (int layout = 0; layout < 10; ++layout) {
            randomizeRoutes(plan, rng, /*poolRate=*/0.15);
            plan.rebuildUnassignedPool();
            assembly.rebuild(plan);
            const std::unique_ptr<Fused> fused = fuse(assembly, plan);
            if (!fused) {
                ++unfused;
                continue;
            }
            fused->objective().rebuild(plan);
            ++layouts;
            if (optimaru::scores_agree(fused->objective().score(), assembly.score())) {
                ++equal;
            } else if (layouts - equal <= 3) {
                std::printf("  MISMATCH: fused %s, assembly %s\n",
                            fromEngineScore(fused->objective().score()).str().c_str(),
                            fromEngineScore(assembly.score()).str().c_str());
            }
        }
    }
    check(unfused == 0 && layouts == 300 && equal == layouts,
          "300 layouts under random knobs: the fused score equals the assembly's (" +
                  std::to_string(equal) + "/" + std::to_string(layouts) + ")");

    for (bool profiles : {false, true}) {
        VehicleRoutePlan plan = fusedPlan(rng, profiles);
        DecomposedCalculator assembly;
        knobbedAssembly(rng).into(assembly);
        randomizeRoutes(plan, rng, /*poolRate=*/0.15);
        plan.rebuildUnassignedPool();
        assembly.rebuild(plan);
        const std::unique_ptr<Fused> fused = fuse(assembly, plan);
        check(fused != nullptr, "a knobbed assembly is fused");
        if (!fused) continue;
        optimaru::Editor<VehicleRoutePlan> editor(plan, fused->objective());
        const optimaru::testing::PreviewParity parity =
                optimaru::testing::run_preview_parity(editor, fused->objective(), /*seed=*/9,
                                                      /*trials=*/3000);
        check(parity.all_equal() && parity.previewed > 1000 && parity.declined == 0,
              std::string(profiles ? "two profiles" : "one profile") +
                      ": every fused preview served and equal to the applied score");
    }

    // The default assembly on a plan whose vehicles set no limit but
    // max_end_time and max_route_duration: the lean calculator, which scores
    // and previews like the assembly too.
    {
        std::mt19937_64 local(12);
        VehicleRoutePlan plan = fusedPlan(local, true);
        plan.profileVisits.clear();
        for (Vehicle& vehicle : plan.vehicles) {
            vehicle.maxStops = 0;
            vehicle.maxTravelTime = 0;
            vehicle.minLoadRatio = 0.0;
            vehicle.fixedCost = 0.0;
            vehicle.capacities.clear();
            vehicle.profileVisitsIndex = -1;
        }
        for (Visit& visit : plan.visits) visit.demands.clear();
        DecomposedCalculator assembly;
        addDefaultConstraints(assembly);
        int equal = 0, lean = 0;
        for (int layout = 0; layout < 50; ++layout) {
            randomizeRoutes(plan, local, /*poolRate=*/0.15);
            plan.rebuildUnassignedPool();
            assembly.rebuild(plan);
            const std::unique_ptr<Fused> fused = fuse(assembly, plan);
            if (!fused) continue;
            lean += fused->lean() ? 1 : 0;
            fused->objective().rebuild(plan);
            equal += optimaru::scores_agree(fused->objective().score(), assembly.score()) ? 1 : 0;
        }
        check(lean == 50 && equal == 50,
              "the default assembly without vehicle limits: lean, and scores as the assembly");
        assembly.rebuild(plan);
        const std::unique_ptr<Fused> fused = fuse(assembly, plan);
        optimaru::Editor<VehicleRoutePlan> editor(plan, fused->objective());
        const optimaru::testing::PreviewParity parity = optimaru::testing::run_preview_parity(
                editor, fused->objective(), /*seed=*/13, /*trials=*/3000);
        check(parity.all_equal() && parity.previewed > 1000 && parity.declined == 0,
              "lean: every preview served and equal to the applied score");

        // Without the route durations: the core five at their defaults, CoreCalculator; a knob
        // away from its default keeps the lean one.
        for (Vehicle& vehicle : plan.vehicles) vehicle.maxRouteDuration = 0;
        assembly.rebuild(plan);
        check(fuse(assembly, plan)->core(), "the core five at their defaults: CoreCalculator");
        DecomposedCalculator knobbed;
        defaultConstraints().weight("travelTimeCost", 2.0).into(knobbed);
        knobbed.rebuild(plan);
        check(fuse(knobbed, plan)->lean(), "a weight away from its default: the lean calculator");

        // Vehicles with deadlines, and vehicleMaxEndTimeCost dropped or at weight 0: not
        // CoreCalculator, which would charge the deadlines the assembly leaves out.
        plan.vehicles[0].maxEndTime = hourMinute(12, 0);
        for (bool dropped : {true, false}) {
            DecomposedCalculator withoutDeadlines;
            ConstraintAssembly picks = defaultConstraints();
            if (dropped) {
                picks.drop("vehicleMaxEndTimeCost");
            } else {
                picks.weight("vehicleMaxEndTimeCost", 0.0);
            }
            picks.into(withoutDeadlines);
            withoutDeadlines.rebuild(plan);
            const std::unique_ptr<Fused> fused = fuse(withoutDeadlines, plan);
            fused->objective().rebuild(plan);
            check(!fused->core() && optimaru::scores_agree(fused->objective().score(),
                                                           withoutDeadlines.score()),
                  std::string("deadlines, vehicleMaxEndTimeCost ") +
                          (dropped ? "dropped" : "at weight 0") +
                          ": not CoreCalculator, and the assembly's score");
        }
        plan.vehicles[0].maxEndTime = 0;
    }

    // Not fused: a constraint no term computes that can cost something, or a
    // plan with what the terms do not read.
    {
        std::mt19937_64 local(5);
        VehicleRoutePlan plan = fusedPlan(local, false);
        auto fusedWith = [&](ConstraintAssembly assembly, const VehicleRoutePlan& p) {
            DecomposedCalculator calculator;
            assembly.into(calculator);
            calculator.rebuild(const_cast<VehicleRoutePlan&>(p));
            return fuse(calculator, p) != nullptr;
        };
        check(fusedWith(defaultConstraints(), plan), "the default assembly is fused");
        check(!fusedWith(defaultConstraints().add(std::make_unique<OnlyLastVehicleCost>(1.0)),
                         plan),
              "a constraint of the caller's own: not fused");
        check(fusedWith(defaultConstraints().add(std::make_unique<OnlyLastVehicleCost>(0.0)), plan),
              "one at weight 0: fused");
        VehicleRoutePlan limited = plan;
        limited.vehicles[0].maxRouteRadiusMeters = 5000.0;
        check(!fusedWith(defaultConstraints(), limited), "a route radius: not fused");
        VehicleRoutePlan breaks = plan;
        breaks.vehicles[0].breaks = {Break{hourMinute(11, 0), hourMinute(13, 0), 1800}};
        check(!fusedWith(defaultConstraints(), breaks), "a break: not fused");
    }

    // ScoreChecks::Full solves with knobbed picks end on the assembly's score.
    int clean = 0;
    for (std::uint64_t seed : {8, 9, 10}) {
        std::mt19937_64 local(seed);
        VehicleRoutePlan plan = fusedPlan(local, seed % 2 == 0);
        for (Vehicle& vehicle : plan.vehicles) vehicle.visitIndices.clear();
        plan.rebuildUnassignedPool();
        DecomposedCalculator calculator;
        knobbedAssembly(local).into(calculator);
        Solver::Config config;
        config.step_limit = 4000;
        config.time_limit = std::chrono::seconds(30);
        config.seed = static_cast<std::int64_t>(seed);
        config.score_checks = optimaru::ScoreChecks::Full;
        try {
            Solver(config).solve(plan, calculator);
        } catch (const optimaru::ScoreMismatchError& e) {
            std::printf("  seed %d: %s\n", static_cast<int>(seed), e.what());
            continue;
        }
        DecomposedCalculator fresh;
        std::mt19937_64 third(seed);
        (void)fusedPlan(third, seed % 2 == 0);
        knobbedAssembly(third).into(fresh);
        // Each level rounded on its own, as Solver::solve stores plan.score: a
        // medium total that is not whole does not survive the fold and back.
        fresh.rebuild(plan);
        fresh.score();
        const auto levels = fresh.level_scores();
        const Score rescored{static_cast<std::int64_t>(levels.hard),
                             optimaru::round_score_level(levels.medium, "medium"),
                             optimaru::round_score_level(levels.soft, "soft")};
        if (plan.score == rescored) {
            ++clean;
        } else {
            std::printf("  seed %d: solve %s, assembly %s\n", static_cast<int>(seed),
                        plan.score.str().c_str(), rescored.str().c_str());
        }
    }
    check(clean == 3,
          "3 ScoreChecks::Full solves on knobbed fused assemblies end on the assembly's score");
    std::printf("\n");
}

int main() {
    verifyAssemblyParity();
    verifyIncremental();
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
    verifyFusedAssembly();

    if (failures == 0) {
        std::printf("All vehicle-routing plugin checks PASSED.\n");
        return 0;
    }
    std::printf("%d vehicle-routing plugin check(s) FAILED.\n", failures);
    return 1;
}
