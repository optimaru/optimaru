// Tests of the vehicle-routing solver: scoring by hand, the default assembly against the full
// recompute, and the search.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair.hpp"
#include "optimaru/testing/preview_parity.hpp"
#include "vrp/model/demo_data.hpp"
#include "vrp/model/domain.hpp"
#include "vrp/model/haversine.hpp"
#include "vrp/model/time_segments.hpp"
#include "vrp/constraints.hpp"
#include "vrp/score/calculation/score_calculator.hpp"
#include "vrp/solver.hpp"
#include "optimaru/testing/check.hpp"

using namespace vrp;

namespace {

Score currentScore(DecomposedCalculator& calculator) { return fromEngineScore(calculator.score()); }

using optimaru::testing::check;
using optimaru::testing::failures;

void checkEqual(const std::string& label, long actual, long expected) {
    const bool ok = (actual == expected);
    std::printf("  [%s] %-46s got=%ld expected=%ld\n", ok ? "PASS" : "FAIL", label.c_str(), actual,
                expected);
    if (!ok) ++failures;
}

// Three locations in Brno, with driving times of 843, 639 and 941 seconds.
VehicleRoutePlan buildFixturePlan() {
    VehicleRoutePlan plan;
    plan.name = "fixture";
    addLocation(plan, 49.288087, 16.562172);                 // LOCATION_1 (depot)
    addLocation(plan, 49.190922, 16.624466);                 // LOCATION_2
    addLocation(plan, 49.1767533245638, 16.50422914190477);  // LOCATION_3
    HaversineDrivingTimeCalculator::fillMissingMatrices(plan);
    return plan;
}

// Every other field keeps its default.
Vehicle vehicleAt(std::string id, int capacity, int home, Seconds departure) {
    Vehicle vehicle;
    vehicle.id = std::move(id);
    vehicle.capacity = capacity;
    vehicle.startLocationIndex = home;
    vehicle.departureTime = departure;
    return vehicle;
}

void testFixtures() {
    std::printf("== Scoring against the fixtures ==\n");

    VehicleRoutePlan plan = buildFixturePlan();
    const int home = 0, loc2 = 1, loc3 = 2;

    const Matrix& seconds = plan.durationMatrices.front();
    checkEqual("drivingTime L1->L2", seconds[home][loc2], 843);
    checkEqual("drivingTime L2->L3", seconds[loc2][loc3], 639);
    checkEqual("drivingTime L1->L3", seconds[home][loc3], 941);
    checkEqual("one profile", static_cast<long long>(plan.distanceMatrices.size()), 1);
    checkEqual("drivingTime = meters at 50 km/h", seconds[home][loc2],
               HaversineDrivingTimeCalculator::metersToDrivingSeconds(
                       plan.distanceMatrices.front()[home][loc2]));

    // vehicleCapacityCost: capacity 100, demands 80 + 40 -> 20 over.
    plan.vehicles = {vehicleAt("1", 100, home, hourMinute(7, 0))};
    plan.visits = {
            Visit{"2", "John", loc2, 80, hourMinute(8, 0), hourMinute(10, 0), 30 * 60},
            Visit{"3", "Paul", loc3, 40, hourMinute(8, 0), hourMinute(10, 0), 30 * 60},
    };
    plan.vehicles[0].visitIndices = {0, 1};
    Score s = ScoreCalculator::score(plan);
    checkEqual("vehicleCapacityCost hard penalty", -s.hard, 20);
    // Open route: home->L2->L3 = 843 + 639.
    checkEqual("travelTimeCost soft penalty (open route)", -s.soft, 1482);
    // Round trip: 843 + 639 + 941 = 2423.
    plan.vehicles[0].endLocationIndex = plan.vehicles[0].startLocationIndex;
    s = ScoreCalculator::score(plan);
    checkEqual("travelTimeCost soft penalty (return to depot)", -s.soft, 2423);
    // Leaves at 7:00, waits at L2 until 8:00, leaves it at 8:30 (30600), reaches L3 at 31239,
    // leaves it at 33039 and is home at 33980: 1580 s past 9:00, plus the 20 over capacity. Open,
    // it ends at L3 (33039): 639 s past.
    plan.vehicles[0].maxEndTime = hourMinute(9, 0);
    s = ScoreCalculator::score(plan);
    checkEqual("vehicleMaxEndTimeCost hard penalty (return to depot)", -s.hard, 20 + 1580);
    plan.vehicles[0].endLocationIndex = -1;
    s = ScoreCalculator::score(plan);
    checkEqual("vehicleMaxEndTimeCost hard penalty (open route)", -s.hard, 20 + 639);
    // Idle, it ends at its departure: 3600 s past a 6:00 deadline.
    plan.vehicles[0].maxEndTime = hourMinute(6, 0);
    plan.vehicles[0].visitIndices.clear();
    s = ScoreCalculator::score(plan);
    checkEqual("vehicleMaxEndTimeCost hard penalty (idle vehicle)", -s.hard, 3600);
    plan.vehicles[0].maxEndTime = 0;
    plan.vehicles[0].visitIndices = {0, 1};

    // One unassigned visit with 30 minutes of service: 30 on medium.
    VehicleRoutePlan plan2;
    addLocation(plan2, 49.288087, 16.562172);
    addLocation(plan2, 49.190922, 16.624466);
    HaversineDrivingTimeCalculator::fillMissingMatrices(plan2);
    plan2.vehicles = {vehicleAt("1", 100, 0, hourMinute(7, 0))};
    plan2.visits = {Visit{"2", "John", 1, 80, hourMinute(8, 0), hourMinute(10, 0), 30 * 60}};
    Score s2 = ScoreCalculator::score(plan2);
    checkEqual("unassignedVisitsCost medium penalty", -s2.medium, 30);
    std::printf("\n");
}

// Whether a plan with indices or quantities out of range is refused.
bool refuses(VehicleRoutePlan plan) {
    try {
        calculateScore(plan);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

void testLargeDemandsAndPlanChecks() {
    std::printf("== Large demands and refused plans ==\n");
    VehicleRoutePlan plan = buildFixturePlan();
    const Seconds open = hourMinute(0, 0), close = hourMinute(23, 0);
    // Three visits of 10^9 on a vehicle of 2 * 10^9: 10^9 over, past an int's range.
    plan.vehicles = {vehicleAt("1", 2000000000, 0, hourMinute(7, 0))};
    plan.visits = {Visit{"a", "a", 1, 1000000000, open, close, 60},
                   Visit{"b", "b", 2, 1000000000, open, close, 60},
                   Visit{"c", "c", 1, 1000000000, open, close, 60}};
    plan.vehicles[0].visitIndices = {0, 1, 2};
    const Score full = calculateScore(plan);
    checkEqual("overload of 3 x 10^9 on capacity 2 x 10^9", -full.hard, 1000000000);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(plan);
    check(currentScore(calculator) == full, "incremental == full on the large demands");

    const VehicleRoutePlan good = plan;
    check(!refuses(good), "the plan itself is accepted");
    plan = good;
    plan.visits[0].locationIndex = 3;
    check(refuses(plan), "a visit location index out of range is refused");
    plan = good;
    plan.vehicles[0].startLocationIndex = -1;
    check(refuses(plan), "a start location index out of range is refused");
    plan = good;
    plan.vehicles[0].endLocationIndex = 3;
    check(refuses(plan), "an end location index out of range is refused");
    plan = good;
    plan.vehicles[0].profileIndex = 1;
    check(refuses(plan), "a profile index out of range is refused");
    plan = good;
    plan.vehicles[0].visitIndices = {0, 3};
    check(refuses(plan), "a route with a visit index out of range is refused");
    plan = good;
    plan.unassignedVisitIndices = {-1};
    check(refuses(plan), "a pool with a visit index out of range is refused");
    plan = good;
    plan.durationMatrices.front().edit().pop_back();
    check(refuses(plan), "a matrix that is not square over the locations is refused");
    plan = good;
    plan.visits[1].serviceDuration = -60;
    check(refuses(plan), "a negative service duration is refused");
    plan = good;
    plan.visits[1].demand = -1;
    check(refuses(plan), "a negative demand is refused");
    plan = good;
    plan.vehicles[0].capacity = -1;
    check(refuses(plan), "a negative capacity is refused");
    plan = good;
    plan.visits[1].unassignedPenaltyMinutes = -2;
    check(refuses(plan), "an unassigned penalty below -1 is refused");
    plan = good;
    plan.visits[0].serviceDuration = -60;
    bool threw = false;
    try {
        Solver().solve(plan);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    check(threw, "solve refuses what calculateScore refuses");
    std::printf("\n");
}

void testScorePacking() {
    std::printf("== hard / medium / soft <-> engine score packing ==\n");
    const std::vector<Score> cases = {
            {0, 0, 0},     {-5, 0, 0},        {0, -30, 0},
            {0, 0, -2423}, {-20, -30, -2423}, {-1, -899999, -999999999},
    };
    bool ok = true;
    for (const Score& s : cases) {
        const Score back = fromEngineScore(toEngineScore(s));
        if (!(back == s)) {
            ok = false;
            std::printf("    round-trip failed: %s -> %s\n", s.str().c_str(), back.str().c_str());
        }
    }
    check(ok, "packing round-trips on every level");

    // Medium still dominates soft after the fold.
    check(toEngineScore({0, -1, 0}).soft < toEngineScore({0, 0, -999999999}).soft,
          "one unassigned visit outranks any travel-time saving");
    std::printf("\n");
}

void testIncrementalMatchesFullRecompute() {
    std::printf("== Default assembly vs full recompute ==\n");
    VehicleRoutePlan plan = buildRandomInstance(40, 5, /*seed=*/11);
    plan.rebuildUnassignedPool();

    DecomposedCalculator calculator;

    addDefaultConstraints(calculator);
    calculator.rebuild(plan);

    using Descriptor = optimaru::SolutionTraits<VehicleRoutePlan>;
    std::mt19937_64 rng(3);
    bool ok = true;
    for (int step = 0; step < 400 && ok; ++step) {
        // Move a random visit between two lists, the unassigned one included, through the
        // calculator's hooks.
        const int list_count = Descriptor::list_count(plan);
        int from = static_cast<int>(rng() % static_cast<std::uint64_t>(list_count));
        if (Descriptor::list_size(plan, from) == 0) continue;
        const int position = static_cast<int>(
                rng() % static_cast<std::uint64_t>(Descriptor::list_size(plan, from)));
        const int to = static_cast<int>(rng() % static_cast<std::uint64_t>(list_count));

        calculator.before_list_edit(from);
        const int element = Descriptor::remove_element(plan, from, position);
        calculator.after_list_edit(from);

        const int insert_at = static_cast<int>(
                rng() % static_cast<std::uint64_t>(Descriptor::list_size(plan, to) + 1));
        calculator.before_list_edit(to);
        Descriptor::insert_element(plan, to, insert_at, element);
        calculator.after_list_edit(to);

        const Score incremental = currentScore(calculator);
        const Score full = ScoreCalculator::score(plan);
        if (!(incremental == full)) {
            ok = false;
            std::printf("    step %d: incremental %s != full %s\n", step, incremental.str().c_str(),
                        full.str().c_str());
        }
    }
    check(ok, "incremental == full recompute over 400 random list moves");
    std::printf("\n");
}

// A solve keeps every visit in exactly one list and reports a score that a full recompute confirms.
void testSolveIntegrity() {
    std::printf("== Engine integration ==\n");
    VehicleRoutePlan plan = buildRandomInstance(60, 6, /*seed=*/5);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(3);
    config.step_limit = 20000;
    config.seed = 5;
    Solver(config).solve(plan);

    std::vector<int> seen(plan.visits.size(), 0);
    for (const Vehicle& vehicle : plan.vehicles) {
        for (int visitIndex : vehicle.visitIndices) ++seen[static_cast<std::size_t>(visitIndex)];
    }
    for (int visitIndex : plan.unassignedVisitIndices) ++seen[static_cast<std::size_t>(visitIndex)];
    bool conserved = true;
    for (int count : seen) conserved = conserved && count == 1;
    check(conserved, "every visit appears exactly once (routes + pool)");

    // The unassigned list holds the visits in no route.
    VehicleRoutePlan copy = plan;
    copy.rebuildUnassignedPool();
    check(copy.unassignedVisitIndices == plan.unassignedVisitIndices,
          "unassigned pool matches the routes");

    const Score reported = plan.score;
    const Score recomputed = ScoreCalculator::score(plan);
    check(reported == recomputed, "reported score matches a full recompute");
    std::printf("    solved 60 visits / 6 vehicles: %s\n", plan.score.str().c_str());

    // One vehicle: route elimination must decline, and the repair must not drop a visit when the
    // unassigned list is the only one left.
    VehicleRoutePlan single = buildRandomInstance(8, 1, /*seed=*/3);
    Solver::Config singleConfig;
    singleConfig.time_limit = std::chrono::seconds(1);
    singleConfig.step_limit = 1000;
    singleConfig.seed = 3;
    singleConfig.score_checks = optimaru::ScoreChecks::Full;
    Solver(singleConfig).solve(single);
    std::vector<int> seenSingle(single.visits.size(), 0);
    for (int visitIndex : single.vehicles[0].visitIndices)
        ++seenSingle[static_cast<std::size_t>(visitIndex)];
    for (int visitIndex : single.unassignedVisitIndices)
        ++seenSingle[static_cast<std::size_t>(visitIndex)];
    bool singleConserved = true;
    for (int count : seenSingle) singleConserved = singleConserved && count == 1;
    check(singleConserved, "one vehicle: every visit appears exactly once");
    std::printf("\n");
}

// Checks every move against a full recompute, with all five ruin operators.
void testFullAssert() {
    std::printf("== FULL_ASSERT (incremental score consistency) ==\n");
    VehicleRoutePlan plan = buildRandomInstance(25, 4, /*seed=*/9);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.step_limit = 1000;
    config.seed = 9;
    config.score_checks = optimaru::ScoreChecks::Full;
    // Kick often, so that ruin and recreate runs within the budget.
    config.ruin_recreate_unimproved_step_trigger = 50;
    config.ruin_recreate_polish_steps = 20;

    bool threw = false;
    try {
        Solver(config).solve(plan);
    } catch (const optimaru::ScoreMismatchError&) {
        threw = true;
    }
    check(!threw, "moves + ruin & recreate pass FULL_ASSERT");

    // Iterated local search as the only strategy: every preview is compared with the applied score,
    // rollbacks included.
    VehicleRoutePlan ilsPlan = buildRandomInstance(40, 5, /*seed=*/11);
    Solver::Config ilsConfig;
    ilsConfig.time_limit = std::chrono::seconds(2);
    ilsConfig.step_limit = 200;
    ilsConfig.seed = 11;
    ilsConfig.score_checks = optimaru::ScoreChecks::Full;
    ilsConfig.iterated_local_search_weight = 1.0;
    ilsConfig.iterated_local_search_max_segment = 3;
    threw = false;
    try {
        Solver(ilsConfig).solve(ilsPlan);
    } catch (const optimaru::ScoreMismatchError&) {
        threw = true;
    }
    check(!threw, "iterated local search passes FULL_ASSERT");
    std::vector<int> seen(ilsPlan.visits.size(), 0);
    for (const Vehicle& vehicle : ilsPlan.vehicles)
        for (int visitIndex : vehicle.visitIndices) ++seen[static_cast<std::size_t>(visitIndex)];
    for (int visitIndex : ilsPlan.unassignedVisitIndices)
        ++seen[static_cast<std::size_t>(visitIndex)];
    bool conserved = true;
    for (int count : seen) conserved = conserved && count == 1;
    check(conserved, "iterated local search: every visit appears exactly once");
    std::printf("\n");
}

// On an instance with tight windows the default search beats plain local search without ruin and
// recreate.
void testAlnsBeatsPlainLocalSearch() {
    std::printf("== ALNS vs plain local search ==\n");
    // Ten seeds, because on most of them the two are level.
    int alnsWins = 0;
    const int seeds = 10;
    for (int seed = 0; seed < seeds; ++seed) {
        VehicleRoutePlan plain = buildRandomInstance(80, 8, /*seed=*/100 + seed);
        VehicleRoutePlan alns = plain;

        Solver::Config base;
        base.time_limit = std::chrono::seconds(3);
        base.step_limit = 20000;
        base.seed = static_cast<std::uint64_t>(seed);

        Solver::Config plainConfig = base;
        plainConfig.ruin_recreate = false;
        plainConfig.ruin_recreate_as_move_weight = 0.0;
        plainConfig.iterated_local_search_weight = 0.0;
        Solver(plainConfig).solve(plain);

        Solver::Config alnsConfig = base;
        alnsConfig.ruin_recreate = true;
        Solver(alnsConfig).solve(alns);

        std::printf("    seed %d: plain %s | ALNS %s\n", seed, plain.score.str().c_str(),
                    alns.score.str().c_str());
        if (alns.score >= plain.score) ++alnsWins;
    }
    check(alnsWins > seeds / 2, "ALNS is at least as good on a majority of seeds");
    std::printf("\n");
}

// Granular descent, ruin and recreate as a move, route elimination and the ejection chain all work
// in several steps, so a bug would show in their rollback: every combination runs under
// ScoreChecks::Full.
void testSearchStrategiesAreConsistent() {
    std::printf("== Search strategy plugins (FULL_ASSERT) ==\n");
    struct Case {
        const char* label;
        double descent;
        double drMove;
        double route_elimination;
        double ejection_chain;
    };
    const Case cases[] = {
            {"none (plain move mix)", 0.0, 0.0, 0.0, 0.0},
            {"descent only", 0.05, 0.0, 0.0, 0.0},
            {"destroy-repair as move only", 0.0, 0.15, 0.0, 0.0},
            {"route elimination only", 0.0, 0.0, 0.15, 0.0},
            {"ejection chain only", 0.0, 0.0, 0.0, 0.15},
            {"descent + destroy-repair", 0.05, 0.15, 0.0, 0.0},
            {"all four, heavily weighted", 0.25, 0.35, 0.35, 0.35},
    };
    for (const Case& testCase : cases) {
        VehicleRoutePlan plan = buildRandomInstance(40, 5, /*seed=*/3);
        Solver::Config config;
        config.time_limit = std::chrono::seconds(2);
        config.step_limit = 500;
        config.seed = 3;
        config.score_checks = optimaru::ScoreChecks::Full;
        config.descent_weight = testCase.descent;
        config.ruin_recreate_as_move_weight = testCase.drMove;
        config.route_elimination_weight = testCase.route_elimination;
        config.ejection_chain_weight = testCase.ejection_chain;
        config.ruin_recreate_unimproved_step_trigger = 50;
        config.ruin_recreate_polish_steps = 10;

        bool threw = false;
        try {
            Solver(config).solve(plan);
        } catch (const optimaru::ScoreMismatchError&) {
            threw = true;
        }

        std::vector<int> seen(plan.visits.size(), 0);
        for (const Vehicle& vehicle : plan.vehicles) {
            for (int visitIndex : vehicle.visitIndices)
                ++seen[static_cast<std::size_t>(visitIndex)];
        }
        for (int visitIndex : plan.unassignedVisitIndices)
            ++seen[static_cast<std::size_t>(visitIndex)];
        bool conserved = true;
        for (int count : seen) conserved = conserved && count == 1;

        const Score reported = plan.score;
        const bool matches = reported == ScoreCalculator::score(plan);
        check(!threw && conserved && matches, testCase.label);
    }
    std::printf("\n");
}

// Settings::unassigned_list: a repair may not unassign a visit it took off a route, however cheap
// that is against an overload; a visit the ruin took from the unassigned list may go back. Without
// the setting the same repair does unassign.
void testRepairNeverParksRoutedVisitsInThePool() {
    std::printf("== Ruin repair keeps routed visits out of the pool ==\n");
    using Descriptor = optimaru::SolutionTraits<VehicleRoutePlan>;
    // Four vehicles with far less capacity than the demand: every insertion costs hard, leaving a
    // visit out only medium.
    auto build = [] {
        VehicleRoutePlan plan = buildRandomInstance(24, 4, /*seed=*/17);
        for (Visit& visit : plan.visits) {
            visit.demand = 10;
            visit.minStartTime = 0;
            visit.maxEndTime = 48 * 3600;
        }
        for (Vehicle& vehicle : plan.vehicles) {
            vehicle.capacity = 10;
            vehicle.departureTime = 0;
            vehicle.visitIndices.clear();
        }
        plan.unassignedVisitIndices.clear();
        for (std::size_t i = 0; i < plan.visits.size(); ++i) {
            if (i + 2 >= plan.visits.size())
                plan.unassignedVisitIndices.push_back(static_cast<int>(i));
            else
                plan.vehicles[i % plan.vehicles.size()].visitIndices.push_back(static_cast<int>(i));
        }
        return plan;
    };
    auto run = [&](int unassigned_list, int& routedToPool, int& poolOriginRouted) {
        VehicleRoutePlan plan = build();
        const int pool = Descriptor::unassigned_list(plan);

        DecomposedCalculator calculator;

        addDefaultConstraints(calculator);
        optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);
        optimaru::ElementIndex<VehicleRoutePlan> index;
        index.build(plan);
        optimaru::Neighborhoods nearby;  // disabled: every position is a candidate
        optimaru::RuinRecreateSettings config;
        optimaru::GreedyRepair<VehicleRoutePlan> repair(index, nearby, config, unassigned_list);

        const int poolVisit = plan.unassignedVisitIndices.front();
        std::vector<int> ruined = {0, 1, 2, 3, 4, 5, poolVisit};
        std::mt19937_64 rng(17);
        repair.ruin(editor, ruined);
        repair.recreate(editor, ruined, rng);

        routedToPool = 0;
        for (int e = 0; e < 6; ++e)
            if (index.list_of(e) == pool) ++routedToPool;
        poolOriginRouted = index.list_of(poolVisit) != pool ? 1 : 0;
        // Every visit is placed exactly once.
        std::vector<int> seen(plan.visits.size(), 0);
        for (const Vehicle& vehicle : plan.vehicles)
            for (int visitIndex : vehicle.visitIndices)
                ++seen[static_cast<std::size_t>(visitIndex)];
        for (int visitIndex : plan.unassignedVisitIndices)
            ++seen[static_cast<std::size_t>(visitIndex)];
        return std::all_of(seen.begin(), seen.end(), [](int c) { return c == 1; });
    };

    int routedToPool = 0, poolOriginRouted = 0;
    const int pool = Descriptor::unassigned_list(build());
    check(run(pool, routedToPool, poolOriginRouted), "excluded repair conserves every visit");
    check(routedToPool == 0, "excluded repair keeps all six routed visits on routes");
    std::printf("    pool-origin visit went back to a route: %d\n", poolOriginRouted);
    check(run(-1, routedToPool, poolOriginRouted), "unconstrained repair conserves every visit");
    check(routedToPool > 0,
          "without the exclusion the same repair parks routed visits in the pool");
    std::printf("\n");
}

// Three vehicles of capacity 10 start as {6,4} {5,3} {4,3} with a demand-5 visit left over. The
// total is exactly 30: the only full assignment moves a 3 from the second route to the third, so
// that the 5 fits beside the other 5. With only ejection chains on, a chain has to insert the visit
// overloaded and repair the overload.
void testEjectionChainFillsTightPool() {
    std::printf("== Ejection chain on a tightly packed fleet ==\n");
    VehicleRoutePlan plan;
    const int home = addLocation(plan, 49.20, 16.60);
    const double offsets[][2] = {{0.01, 0.00}, {0.00, 0.01},   {-0.01, 0.00}, {0.00, -0.01},
                                 {0.01, 0.01}, {-0.01, -0.01}, {0.01, -0.01}};
    const int demands[] = {6, 4, 5, 3, 4, 3, 5};
    for (int i = 0; i < 7; ++i) {
        Visit visit;
        visit.id = std::to_string(i);
        visit.name = visit.id;
        visit.locationIndex = addLocation(plan, 49.20 + offsets[i][0], 16.60 + offsets[i][1]);
        visit.demand = demands[i];
        visit.minStartTime = 0;
        visit.maxEndTime = 24 * 3600;
        visit.unassignedPenaltyMinutes = 1000;
        plan.visits.push_back(visit);
    }
    HaversineDrivingTimeCalculator::fillMissingMatrices(plan);
    for (int v = 0; v < 3; ++v) plan.vehicles.push_back(vehicleAt(std::to_string(v), 10, home, 0));
    plan.vehicles[0].visitIndices = {0, 1};
    plan.vehicles[1].visitIndices = {2, 3};
    plan.vehicles[2].visitIndices = {4, 5};
    // Every route would be over capacity, so the construction leaves visit 6 (demand 5) unassigned.

    // Several seeds, so that the check does not rest on one lucky run.
    bool allFilled = true;
    for (std::uint64_t seed = 1; seed <= 3; ++seed) {
        VehicleRoutePlan run = plan;
        Solver::Config config;
        config.time_limit = std::chrono::seconds(5);
        config.step_limit = 50;
        config.seed = seed;
        config.score_checks = optimaru::ScoreChecks::Full;
        config.ruin_recreate = false;
        config.descent_weight = 0.0;
        config.ruin_recreate_as_move_weight = 0.0;
        config.route_elimination_weight = 0.0;
        config.iterated_local_search_weight = 0.0;  // its ruin/repair could fill the pool too
        config.ejection_chain_weight = 1.0;
        Solver(config).solve(run);
        std::printf("    seed %llu: %s\n", static_cast<unsigned long long>(seed),
                    run.score.str().c_str());
        allFilled = allFilled && run.score.hard == 0 && run.unassignedVisitIndices.empty();
    }
    check(allFilled, "every visit assigned within capacity on every seed");
    std::printf("\n");
}

// Every move preview equals the applied score, for every kind of move. The Editor applies each
// move, scores it and undoes it.
//
// `nonMetric`: random driving times against the triangle inequality and tight deadlines, so that
// some routes are late. `waiting`: one window opens after every departure, so every preview walks
// the candidate route. `staggered`: a departure time per vehicle, and every other vehicle returns
// home. `profiles`: every other vehicle on a slower, non-metric matrix, and one route ends at
// another vehicle's depot.
void testPreviewsMatchAppliedScore(bool nonMetric, bool waiting = false, bool staggered = false,
                                   bool profiles = false) {
    std::printf("== Move previews vs applied score (%s) ==\n",
                profiles    ? "two profiles, an end at another depot"
                : waiting   ? "waiting: previews by walking the candidate route"
                : staggered ? "staggered departures, round trips, late routes"
                : nonMetric ? "non-metric matrix, late routes"
                            : "metric matrix");
    VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/21);
    std::mt19937_64 matrixRng(7);
    for (Visit& visit : plan.visits) {
        visit.minStartTime = 0;
        visit.maxEndTime = nonMetric ? 5 * 3600 : 48 * 3600;
    }
    if (waiting) plan.visits.front().minStartTime = 3600;  // opens after the 0s departure
    if (nonMetric) {
        for (auto& row : plan.durationMatrices.front().edit())
            for (Seconds& cell : row) cell = static_cast<Seconds>(matrixRng() % 3600);
    }
    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        Vehicle& vehicle = plan.vehicles[v];
        // Every window opens at 0, so a later departure never makes a visit wait.
        vehicle.departureTime = staggered ? static_cast<Seconds>(600 * v) : 0;
        vehicle.endLocationIndex = (staggered && v % 2 == 1) ? vehicle.startLocationIndex : -1;
        vehicle.visitIndices.clear();
    }
    if (profiles) {
        Matrix slower = plan.durationMatrices.front();
        for (auto& row : slower)
            for (Seconds& cell : row) cell = cell * 3 / 2 + static_cast<Seconds>(matrixRng() % 600);
        plan.durationMatrices.push_back(std::move(slower));
        plan.distanceMatrices.push_back(plan.distanceMatrices.front());
        for (std::size_t v = 0; v < plan.vehicles.size(); v += 2) plan.vehicles[v].profileIndex = 1;
        plan.vehicles[1].endLocationIndex = plan.vehicles[2].startLocationIndex;
    }
    // Round-robin routes; the last four visits are unassigned, so that moves with that list are
    // covered.
    plan.unassignedVisitIndices.clear();
    for (std::size_t i = 0; i < plan.visits.size(); ++i) {
        if (i + 4 >= plan.visits.size())
            plan.unassignedVisitIndices.push_back(static_cast<int>(i));
        else
            plan.vehicles[i % plan.vehicles.size()].visitIndices.push_back(static_cast<int>(i));
    }

    DecomposedCalculator calculator;

    addDefaultConstraints(calculator);
    optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);
    const optimaru::testing::PreviewParity parity =
            optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/21, /*trials=*/3000);
    std::printf("    %d moves checked, %d previewed, %d declined\n", parity.checked,
                parity.previewed, parity.declined);
    check(parity.all_equal() && parity.previewed > 1000, "every preview equals the applied score");
    check(parity.declined == 0, "every preview is served");
    std::printf("\n");
}
// Every run [b, e) of random sequences of 1 to 40 visits, forward and backward, at arrivals before,
// inside and after the windows, against a walk. A third of the visits have their window as one
// explicit TimeWindow.
void testTimeSegmentTableMatchesWalk() {
    std::printf("== Time-window segments vs a walk ==\n");
    VehicleRoutePlan plan = buildRandomInstance(40, 1, /*seed=*/31);
    std::mt19937_64 rng(11);
    for (std::size_t i = 0; i < plan.visits.size(); ++i) {
        Visit& visit = plan.visits[i];
        visit.minStartTime = hourMinute(8, 0) + static_cast<Seconds>(rng() % (6 * 3600));
        visit.maxEndTime =
                visit.minStartTime + visit.serviceDuration + static_cast<Seconds>(rng() % 7200);
        if (i % 3 == 0) visit.timeWindows = {TimeWindow{visit.minStartTime, visit.maxEndTime}};
    }
    const Matrix& drive = plan.durationMatrices.front();
    long checks = 0;
    long mismatches = 0;
    for (int trial = 0; trial < 60; ++trial) {
        const std::size_t n = 1 + static_cast<std::size_t>(rng() % 40);
        std::vector<int> elements(plan.visits.size());
        for (std::size_t i = 0; i < elements.size(); ++i) elements[i] = static_cast<int>(i);
        std::shuffle(elements.begin(), elements.end(), rng);
        elements.resize(n);
        for (const bool backward : {false, true}) {
            TimeSegmentTable table;
            table.build(plan, elements, drive, backward);
            const auto at = [&](std::size_t k) -> const Visit& {
                return plan.visits[static_cast<std::size_t>(elements[backward ? n - 1 - k : k])];
            };
            for (std::size_t b = 0; b < n; ++b) {
                for (std::size_t e = b + 1; e <= n; ++e) {
                    const TimeSegment segment = table.of(b, e);
                    for (int probe = 0; probe < 4; ++probe) {
                        const Seconds t =
                                hourMinute(6, 0) + static_cast<Seconds>(rng() % (12 * 3600));
                        Seconds arrival = t;
                        Seconds departure = 0;
                        bool onTime = true;
                        for (std::size_t k = b; k < e; ++k) {
                            const Visit& visit = at(k);
                            if (k > b) {
                                arrival = departure +
                                          drive[static_cast<std::size_t>(at(k - 1).locationIndex)]
                                               [static_cast<std::size_t>(visit.locationIndex)];
                            }
                            if (visit.overrun(arrival) > 0) onTime = false;
                            departure = visit.serviceStart(arrival) + visit.serviceDuration;
                        }
                        ++checks;
                        if (segment.departure(t) != departure || segment.onTime(t) != onTime)
                            ++mismatches;
                    }
                }
            }
        }
    }
    std::printf("    %ld runs and arrival times checked\n", checks);
    check(checks > 50000 && mismatches == 0, "every segment equals the walk");
    std::printf("\n");
}
// The same on a plan with oneWindowEach, whose previews time the candidate route from the segments
// of its pieces. Windows open at random after departure and close soon after, so most candidate
// routes wait and many are late.
void testTimedPreviewsMatchAppliedScore(bool staggered, bool profiles) {
    std::printf("== Move previews vs applied score (time-window segments%s%s) ==\n",
                staggered ? ", staggered departures" : "", profiles ? ", two profiles" : "");
    VehicleRoutePlan plan = buildRandomInstance(30, 4, /*seed=*/23);
    std::mt19937_64 rng(5);
    for (Visit& visit : plan.visits) {
        visit.minStartTime = hourMinute(8, 0) + static_cast<Seconds>(rng() % (6 * 3600));
        visit.maxEndTime =
                visit.minStartTime + visit.serviceDuration + static_cast<Seconds>(rng() % 7200);
        // The window as one explicit TimeWindow.
        if (rng() % 3 == 0) visit.timeWindows = {TimeWindow{visit.minStartTime, visit.maxEndTime}};
    }
    for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
        Vehicle& vehicle = plan.vehicles[v];
        vehicle.departureTime = hourMinute(7, 0) + (staggered ? static_cast<Seconds>(900 * v) : 0);
        vehicle.endLocationIndex = v % 2 == 1 ? vehicle.startLocationIndex : -1;
        vehicle.visitIndices.clear();
    }
    if (profiles) {
        Matrix slower = plan.durationMatrices.front();
        for (auto& row : slower)
            for (Seconds& cell : row) cell = cell * 3 / 2 + static_cast<Seconds>(rng() % 600);
        plan.durationMatrices.push_back(std::move(slower));
        plan.distanceMatrices.push_back(plan.distanceMatrices.front());
        for (std::size_t v = 0; v < plan.vehicles.size(); v += 2) plan.vehicles[v].profileIndex = 1;
    }
    plan.unassignedVisitIndices.clear();
    for (std::size_t i = 0; i < plan.visits.size(); ++i) {
        if (i + 4 >= plan.visits.size())
            plan.unassignedVisitIndices.push_back(static_cast<int>(i));
        else
            plan.vehicles[i % plan.vehicles.size()].visitIndices.push_back(static_cast<int>(i));
    }
    plan.oneWindowEach = true;

    DecomposedCalculator calculator;

    addDefaultConstraints(calculator);
    optimaru::Editor<VehicleRoutePlan> editor(plan, calculator);
    const optimaru::testing::PreviewParity parity =
            optimaru::testing::run_preview_parity(editor, calculator, /*seed=*/23, /*trials=*/4000);
    std::printf("    %d moves checked, %d previewed, %d declined\n", parity.checked,
                parity.previewed, parity.declined);
    check(parity.all_equal() && parity.previewed > 1000, "every preview equals the applied score");
    check(parity.declined == 0, "every preview is served");
    check(currentScore(calculator).hard < 0, "the routes are late (lateness is exercised)");
    std::printf("\n");
}
// stop_at_first_feasible's limit (0, INT64_MIN, INT64_MIN) compares hard only: no soft score,
// however low, misses the stop.
void verifyStopAtFirstFeasibleLimit() {
    std::printf("== stop_at_first_feasible's limit is hard-only ==\n");
    const optimaru::Score limit = toEngineScoreLimit(Score{0, kNoLevelFloor, kNoLevelFloor});
    check(limit.hard == 0 && std::isinf(limit.soft) && limit.soft < 0.0,
          "(0, INT64_MIN, INT64_MIN) -> engine limit (0, -inf)");
    check(optimaru::Score{0, -1e30} >= limit && toEngineScore(Score{0, -5, -(1LL << 62)}) >= limit,
          "a feasible score with any soft (-1e30; medium -5, soft -2^62) reaches it");
    check(!(optimaru::Score{-1, 0.0} >= limit), "an infeasible score does not");
    check(toEngineScoreLimit(Score{0, kNoLevelFloor, 0}).soft ==
                          -std::numeric_limits<double>::infinity() &&
                  toEngineScoreLimit(Score{0, 0, kNoLevelFloor}).soft ==
                          -std::numeric_limits<double>::infinity(),
          "INT64_MIN on medium or on soft drops the soft-side floor");
    const Score other{-2, -3, -5};
    check(toEngineScoreLimit(other) == toEngineScore(other), "any other limit folds like a score");
    std::printf("\n");
}

}  // namespace

// The engine finds the unassigned list through the traits.
static_assert(optimaru::has_unassigned_list_v<optimaru::SolutionTraits<vrp::VehicleRoutePlan>,
                                              vrp::VehicleRoutePlan>,
              "the traits name the unassigned pool");

// Copies of a plan share its matrices until one is edited.
void testCopiesShareTheMatrices() {
    const VehicleRoutePlan plan = buildFixturePlan();
    VehicleRoutePlan copy = plan;
    check(&copy.durationMatrices.front().get() == &plan.durationMatrices.front().get(),
          "a copy shares the matrices of its plan");
    copy.durationMatrices.front().edit()[0][1] += 1;
    check(copy.durationMatrices.front()[0][1] == plan.durationMatrices.front()[0][1] + 1,
          "an edit changes one plan only");
}

int main() {
    verifyStopAtFirstFeasibleLimit();
    testFixtures();
    testCopiesShareTheMatrices();
    testLargeDemandsAndPlanChecks();
    testScorePacking();
    testIncrementalMatchesFullRecompute();
    testPreviewsMatchAppliedScore(/*nonMetric=*/false);
    testPreviewsMatchAppliedScore(/*nonMetric=*/true);
    testPreviewsMatchAppliedScore(/*nonMetric=*/false, /*waiting=*/true);
    testPreviewsMatchAppliedScore(/*nonMetric=*/true, /*waiting=*/true);
    testPreviewsMatchAppliedScore(/*nonMetric=*/true, /*waiting=*/false, /*staggered=*/true);
    testPreviewsMatchAppliedScore(/*nonMetric=*/false, /*waiting=*/false, /*staggered=*/false,
                                  /*profiles=*/true);
    testPreviewsMatchAppliedScore(/*nonMetric=*/true, /*waiting=*/false, /*staggered=*/true,
                                  /*profiles=*/true);
    testTimeSegmentTableMatchesWalk();
    testTimedPreviewsMatchAppliedScore(/*staggered=*/false, /*profiles=*/false);
    testTimedPreviewsMatchAppliedScore(/*staggered=*/true, /*profiles=*/true);
    testSolveIntegrity();
    testFullAssert();
    testSearchStrategiesAreConsistent();
    testRepairNeverParksRoutedVisitsInThePool();
    testEjectionChainFillsTightPool();
    testAlnsBeatsPlainLocalSearch();

    if (failures == 0) {
        std::printf("All vehicle-routing tests PASSED.\n");
        return 0;
    }
    std::printf("%d vehicle-routing test(s) FAILED.\n", failures);
    return 1;
}
