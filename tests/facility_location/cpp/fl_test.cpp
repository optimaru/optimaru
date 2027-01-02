// Tests of the scoring, distance weights, given distances and the default solve.
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "fl/model/domain.hpp"
#include "fl/constraints.hpp"
#include "fl/score/calculation/score_calculator.hpp"
#include "fl/solver.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/testing/check.hpp"

using namespace fl;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

void checkScore(const std::string& label, const Score& actual, long expectedHard,
                double expectedSoft) {
    const bool ok = (actual.hard == expectedHard && std::fabs(actual.soft - expectedSoft) < 1e-9);
    std::printf("  [%s] %-42s got=%s expected=%ldhard/%gsoft\n", ok ? "PASS" : "FAIL",
                label.c_str(), actual.str().c_str(), expectedHard, expectedSoft);
    if (!ok) ++failures;
}

void addFacility(FacilityLocationProblem& problem, double latitude, double longitude,
                 std::int64_t setupCost, std::int64_t capacity) {
    Facility facility;
    facility.id = "F" + std::to_string(problem.facilities.size());
    facility.location = {latitude, longitude};
    facility.setupCost = setupCost;
    facility.capacity = capacity;
    problem.facilities.push_back(facility);
}

void addConsumer(FacilityLocationProblem& problem, double latitude, double longitude,
                 std::int64_t demand, int facility = -1) {
    Consumer consumer;
    consumer.id = "C" + std::to_string(problem.consumers.size());
    consumer.location = {latitude, longitude};
    consumer.demand = demand;
    consumer.facility = facility;
    problem.consumers.push_back(consumer);
}

// Each constraint against hand-calculated scores. The offsets in degrees are exact in binary: 0.25
// deg = 27750 m, and (0.75, 1.0) is 1.25 deg = 138750 m.
void verifyConstraints() {
    std::printf("== (a) Verifying each constraint in isolation ==\n");

    // Demand 30 on capacity 20: 10 over.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, /*setupCost*/ 0, /*capacity*/ 20);
        addConsumer(p, 0, 0, /*demand*/ 15, /*facility*/ 0);
        addConsumer(p, 0, 0, /*demand*/ 15, /*facility*/ 0);
        checkScore("facilityCapacityCost overflow", ScoreCalculator::score(p), -10, 0);
    }
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 0, 20);
        addConsumer(p, 0, 0, 15, 0);
        checkScore("facilityCapacityCost within (zero)", ScoreCalculator::score(p), 0, 0);
    }
    // A facility without consumers costs nothing, even with a negative capacity.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 0, -5);  // unused
        addFacility(p, 0, 0, 0, 20);
        addConsumer(p, 0, 0, 15, 1);
        checkScore("facilityCapacityCost ignores unused", ScoreCalculator::score(p), 0, 0);
    }
    // Setup cost, weight 2.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, /*setupCost*/ 1000, /*capacity*/ 100);
        addConsumer(p, 0, 0, 1, 0);
        checkScore("setupCost used once", ScoreCalculator::score(p), 0, -2000);
    }
    // A second consumer on the same facility adds no setup cost.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 1000, 100);
        addConsumer(p, 0, 0, 1, 0);
        addConsumer(p, 0, 0, 1, 0);
        checkScore("setupCost not repeated", ScoreCalculator::score(p), 0, -2000);
    }
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 1000, 100);
        addFacility(p, 0, 0, 500, 100);
        addConsumer(p, 0, 0, 1, 0);
        addConsumer(p, 0, 0, 1, 1);
        checkScore("setupCost per used facility", ScoreCalculator::score(p), 0, -3000);
    }
    // An unused facility costs no setup.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, /*setupCost*/ 5000, /*capacity*/ 100);  // unused
        addFacility(p, 0, 0, /*setupCost*/ 0, /*capacity*/ 100);
        addConsumer(p, 0, 0, 1, 1);
        checkScore("setupCost unused facility (zero)", ScoreCalculator::score(p), 0, 0);
    }
    // 0.25 deg = 27750 m, weight 6.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 0, 100);
        addConsumer(p, 0, 0.25, 1, 0);
        checkScore("distance 0.25 deg x weight 6", ScoreCalculator::score(p), 0, -166500);
    }
    // (0.75, 1.0) is 1.25 deg = 138750 m.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 0, 100);
        addConsumer(p, 0.75, 1.0, 1, 0);
        checkScore("distance 3-4-5 triangle", ScoreCalculator::score(p), 0, -832500);
    }
    {
        FacilityLocationProblem p;
        addFacility(p, 0.5, 0.5, 0, 100);
        addConsumer(p, 0.5, 0.5, 1, 0);
        checkScore("distance on the facility (zero)", ScoreCalculator::score(p), 0, 0);
    }
    // An unassigned consumer costs nothing.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 1000, 5);
        addConsumer(p, 0, 0.25, 10);  // unassigned
        checkScore("unassigned contributes nothing", ScoreCalculator::score(p), 0, 0);
    }
    // All three at once:
    //   A (setup 100, capacity 10) has demand 8 + 7: hard -5
    //   B (setup 200, capacity 50) has one consumer 0.25 deg away: 27750 m
    //   soft = -(2 * (100 + 200) + 6 * 27750) = -167100
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 100, 10);
        addFacility(p, 0, 1.0, 200, 50);
        addConsumer(p, 0, 0, 8, 0);
        addConsumer(p, 0, 0, 7, 0);
        addConsumer(p, 0, 0.75, 3, 1);
        checkScore("combined", ScoreCalculator::score(p), -5, -167100);
    }
    std::printf("\n");
}

// A random instance: total capacity `slack` times the total demand, spread evenly.
FacilityLocationProblem buildRandomInstance(int facilityCount, int consumerCount,
                                            std::uint64_t seed, std::int64_t demandEach = 15,
                                            std::int64_t slack = 5) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> latitudes(51.44, 51.56);
    std::uniform_real_distribution<double> longitudes(-0.16, -0.01);
    std::uniform_int_distribution<std::int64_t> setupCosts(20000, 80000);

    FacilityLocationProblem problem;
    problem.southWestCorner = {51.44, -0.16};
    problem.northEastCorner = {51.56, -0.01};
    const std::int64_t capacityEach = slack * demandEach * consumerCount / facilityCount;
    for (int f = 0; f < facilityCount; ++f) {
        addFacility(problem, latitudes(rng), longitudes(rng), setupCosts(rng), capacityEach);
    }
    for (int c = 0; c < consumerCount; ++c) {
        addConsumer(problem, latitudes(rng), longitudes(rng), demandEach);
    }
    return problem;
}

// Random weights in [0, 40), some 0, and a random distance matrix.
void weighAndGiveDistances(FacilityLocationProblem& p, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> weight(0.0, 40.0);
    p.distances.assign(p.consumers.size(), std::vector<std::int64_t>(p.facilities.size(), 0));
    for (std::size_t c = 0; c < p.consumers.size(); ++c) {
        p.consumers[c].distanceWeight = (c % 7 == 0) ? 0.0 : weight(rng);
        for (std::size_t f = 0; f < p.facilities.size(); ++f) {
            p.distances[c][f] = static_cast<std::int64_t>(rng() % 200000);
        }
    }
}

// The default constraints over a random walk; fl_plugin_test.cpp walks without weights or given
// distances.
void verifyWeightedIncremental() {
    std::printf("== (e) Incremental scoring with weights + given distances ==\n");
    FacilityLocationProblem p = buildRandomInstance(/*facilities*/ 8,
                                                    /*consumers*/ 40,
                                                    /*seed*/ 7,
                                                    /*demandEach*/ 15,
                                                    /*slack*/ 1);  // tight: over-capacity happens
    weighAndGiveDistances(p, 99);

    ScoreCalculator::prepare(p);
    DecomposedCalculator calc;
    addDefaultConstraints(calc);
    optimaru::Editor<FacilityLocationProblem> editor(p, calc);
    FacilityLocationProblem shadow = p;

    std::mt19937_64 rng(123);
    const int consumerCount = p.consumerCount();
    const int value_count = p.facilityCount();
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    int mismatches = 0;
    const int steps = 3000;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
            // A change; one time in ten to unassigned.
            const int consumer = static_cast<int>(rng() % consumerCount);
            const int value = (unit(rng) < 0.10) ? -1 : static_cast<int>(rng() % value_count);
            editor.assign(consumer, value);
        } else {
            const int a = static_cast<int>(rng() % consumerCount);
            const int b = static_cast<int>(rng() % consumerCount);
            const int va = p.consumers[a].facility;
            const int vb = p.consumers[b].facility;
            editor.assign(a, vb);
            editor.assign(b, va);
        }
        for (int i = 0; i < consumerCount; ++i) {
            shadow.consumers[i].facility = p.consumers[i].facility;
        }
        const Score full = ScoreCalculator::score(shadow);
        const Score incremental = editor.score();
        if (full.hard != incremental.hard || std::fabs(full.soft - incremental.soft) > 1e-9) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(steps) + " random moves, incremental == full recompute");
    std::printf("\n");
}

// The engine checks every move's incremental score against a full recompute and throws
// ScoreMismatchError when they differ.
void verifyFullAssertSolve() {
    std::printf("== (b) FULL_ASSERT solve ==\n");
    FacilityLocationProblem p = buildRandomInstance(/*facilities*/ 6,
                                                    /*consumers*/ 20,
                                                    /*seed*/ 11,
                                                    /*demandEach*/ 15,
                                                    /*slack*/ 2);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.step_limit = 5000;
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    // Kick early, so that ScoreChecks::Full covers ruin and recreate too.
    config.ruin_recreate_unimproved_step_trigger = 200;
    config.ruin_recreate_polish_steps = 100;

    bool corrupted = false;
    Score final{};
    try {
        Solver solver(config);
        solver.solve(p);
        final = p.score;
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  ScoreMismatchError: %s\n", e.what());
    }
    check(!corrupted, "FULL_ASSERT solve without score corruption");
    if (!corrupted) {
        const Score recomputed = ScoreCalculator::score(p);
        check(final.hard == recomputed.hard && std::fabs(final.soft - recomputed.soft) < 1e-9,
              "solver-reported score == full recompute");
    }
    std::printf("\n");
}

// 30 facilities of capacity 150 and 60 consumers of demand 15 must reach hard 0 with every consumer
// assigned.
void verifyDemoScaleSolve() {
    std::printf("== (c) Demo-scale solve reaches 0hard ==\n");
    FacilityLocationProblem p = buildRandomInstance(/*facilities*/ 30,
                                                    /*consumers*/ 60,
                                                    /*seed*/ 21,
                                                    /*demandEach*/ 15,
                                                    /*slack*/ 5);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(3);
    config.step_limit = 20000;
    config.seed = 5;
    Solver solver(config);
    solver.solve(p);

    bool allAssigned = true;
    for (const Consumer& consumer : p.consumers) {
        if (!consumer.isAssigned()) allAssigned = false;
    }
    check(allAssigned, "every consumer assigned after the solve");
    check(p.score.hard == 0, "demo-scale instance reaches 0hard");
    const Score recomputed = ScoreCalculator::score(p);
    check(p.score.hard == recomputed.hard && std::fabs(p.score.soft - recomputed.soft) < 1e-9,
          "solver-reported score == full recompute");
    std::printf("\n");
}

// With parallel starts the winner comes back complete, with its own score.
void verifyParallelSolve() {
    std::printf("== (d) Parallel multi-start solve ==\n");
    FacilityLocationProblem p = buildRandomInstance(/*facilities*/ 20,
                                                    /*consumers*/ 40,
                                                    /*seed*/ 31,
                                                    /*demandEach*/ 15,
                                                    /*slack*/ 4);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.step_limit = 20000;
    config.seed = 9;
    config.parallel_solver_count = 3;
    Solver solver(config);
    solver.solve(p);

    bool allAssigned = true;
    for (const Consumer& consumer : p.consumers) {
        if (!consumer.isAssigned()) allAssigned = false;
    }
    check(allAssigned, "every consumer assigned after the parallel solve");
    check(p.score.hard == 0, "parallel solve reaches 0hard");
    const Score recomputed = ScoreCalculator::score(p);
    check(p.score.hard == recomputed.hard && std::fabs(p.score.soft - recomputed.soft) < 1e-9,
          "winning worker's score == full recompute");
    std::printf("\n");
}

void verifyWeightsAndMatrix() {
    std::printf("== (e) Distance weights and a given distance matrix ==\n");
    {
        // 0.25 deg = 27750 m; weight 2.5 gives 69375.
        FacilityLocationProblem p;
        addFacility(p, 0.0, 0.0, 100, 10);
        addConsumer(p, 0.25, 0.0, 5, 0);
        p.consumers[0].distanceWeight = 2.5;
        checkScore("weighted distance (Euclidean)", ScoreCalculator::score(p), 0,
                   -(2.0 * 100 + 6.0 * 69375));
        check(p.totalDistanceMeters() == 27750, "total_distance_meters stays unweighted");
    }
    {
        FacilityLocationProblem p;
        addFacility(p, 0.0, 0.0, 100, 10);
        addConsumer(p, 0.25, 0.0, 5, 0);
        p.consumers[0].distanceWeight = 2.5;
        p.distances = {{1001}};
        // llround(1001 x 2.5) = 2503: 2502.5 rounds away from zero.
        checkScore("weighted distance (given matrix)", ScoreCalculator::score(p), 0,
                   -(2.0 * 100 + 6.0 * 2503));
        check(p.totalDistanceMeters() == 1001, "total_distance_meters reads the given matrix");
    }
    const auto refused = [](FacilityLocationProblem p, const char* label) {
        bool threw = false;
        try {
            ScoreCalculator::score(p);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, label);
    };
    FacilityLocationProblem base;
    addFacility(base, 0.0, 0.0, 100, 10);
    addFacility(base, 1.0, 0.0, 100, 10);
    addConsumer(base, 0.25, 0.0, 5, 0);
    FacilityLocationProblem p = base;
    p.distances = {{1, 2}, {3, 4}};
    refused(p, "a matrix with a row too many is refused");
    p.distances = {{1}};
    refused(p, "a row with a value too few is refused");
    p.distances = {{1, -2}};
    refused(p, "a negative distance is refused");
    p = base;
    p.consumers[0].distanceWeight = -1.0;
    refused(p, "a negative weight is refused");
    p.consumers[0].distanceWeight = std::nan("");
    refused(p, "a NaN weight is refused");
    p.consumers[0].distanceWeight = 1e12;  // 27750 m x 1e12 > 2^53
    refused(p, "a weighted distance above 2^53 is refused");
    p = base;
    p.distances = {{FacilityLocationProblem::kMaxExactCost + 1, 0}};
    refused(p, "a given distance above 2^53 is refused");
    {
        bool threw = false;
        FacilityLocationProblem wrong = base;
        wrong.distances = {{1}};
        try {
            (void)wrong.totalDistanceMeters();
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, "total_distance_meters refuses a wrong matrix");
    }
    std::printf("\n");

    verifyWeightedIncremental();

    std::printf("== (e) FULL_ASSERT solve with weights + given distances ==\n");
    FacilityLocationProblem solved = buildRandomInstance(6, 30, 11, 15, 2);
    weighAndGiveDistances(solved, 5);
    Solver::Config config;
    config.time_limit = std::chrono::seconds(1);
    config.step_limit = 5000;
    config.seed = 5;
    config.score_checks = optimaru::ScoreChecks::Full;
    Solver(config).solve(solved);
    check(solved.score.hard == 0, "weighted FULL_ASSERT solve reaches 0hard");
    std::printf("\n");
}

// OpenFacilityMove (off by default): ScoreChecks::Full solves from nothing and from the solution
// found.
void verifyOpenFacilityMove() {
    std::printf("== OpenFacilityMove under FULL_ASSERT ==\n");
    check(!Solver::Config{}.own_moves.on<OpenFacilityMove>(), "OpenFacilityMove is off by default");
    FacilityLocationProblem p = buildRandomInstance(12, 40, 17, 15, 3);
    Solver::Config config;
    config.time_limit = std::chrono::seconds(60);
    config.step_limit = 4000;
    config.seed = 9;
    config.own_moves.on<OpenFacilityMove>() = true;
    config.custom_move_probability = 0.5;
    config.score_checks = optimaru::ScoreChecks::Full;
    bool corrupted = false;
    try {
        Solver(config).solve(p);
        Solver(config).solve(p);
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  ScoreMismatchError: %s\n", e.what());
    }
    check(!corrupted, "two FULL_ASSERT solves with OpenFacilityMove without score corruption");
    if (!corrupted) {
        const Score recomputed = ScoreCalculator::score(p);
        check(p.score.hard == 0 && p.score.hard == recomputed.hard &&
                      std::fabs(p.score.soft - recomputed.soft) < 1e-9,
              "feasible, and the solver-reported score == full recompute");
    }
    std::printf("\n");
}

}  // namespace

int main() {
    verifyConstraints();
    verifyFullAssertSolve();
    verifyDemoScaleSolve();
    verifyParallelSolve();
    verifyWeightsAndMatrix();
    verifyOpenFacilityMove();

    if (failures == 0) {
        std::printf("All facility-location checks PASSED.\n");
        return 0;
    }
    std::printf("%d facility-location check(s) FAILED.\n", failures);
    return 1;
}
