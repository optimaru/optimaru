// Facility-location unit tests (engine test/ style: check() + non-zero exit on
// any failure):
//   (a) every constraint verified in isolation against hand-computed scores,
//       a violating (positive) and a clean (zero) case each, at the
//       components' kDefaultWeight (1 / 2 / 6)
//   (b) incremental score == full recompute across a long random walk driven
//       through the engine's Editor protocol (before/set/after)
//   (c) a small instance solved under ScoreChecks::ScoreChecks::Full
//   (d) a demo-scale instance reaches 0hard with every consumer assigned
//   (e) the parallel multi-start path (its own workers, so CloseFacilityMove
//       is registered in each) returns a consistent best solution
//   (f) consumer distance weights and a given distance matrix: hand-computed
//       scores, refused shapes, and (b) and (c) again with both set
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

// -------------------------------------------------------------------------
// (a) Each constraint in isolation, full recompute vs hand-computed scores.
// Degree offsets are chosen binary-exact (0.25, 0.75, 1.0) so the expected
// meter distances are unambiguous: 0.25 deg = 27750 m, and the (0.75, 1.0)
// right triangle gives 1.25 deg = 138750 m.
// -------------------------------------------------------------------------
void verifyConstraints() {
    std::printf("== (a) Verifying each constraint in isolation ==\n");

    // hard 1: facilityCapacityCost — demand 30 on capacity 20 -> -10.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, /*setupCost*/ 0, /*capacity*/ 20);
        addConsumer(p, 0, 0, /*demand*/ 15, /*facility*/ 0);
        addConsumer(p, 0, 0, /*demand*/ 15, /*facility*/ 0);
        checkScore("facilityCapacityCost overflow", ScoreCalculator::score(p), -10, 0);
    }
    // hard 1: demand within capacity costs nothing.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 0, 20);
        addConsumer(p, 0, 0, 15, 0);
        checkScore("facilityCapacityCost within (zero)", ScoreCalculator::score(p), 0, 0);
    }
    // hard 1: a facility no consumer
    // uses is never penalized — even with a pathological negative capacity.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 0, -5);  // unused
        addFacility(p, 0, 0, 0, 20);
        addConsumer(p, 0, 0, 15, 1);
        checkScore("facilityCapacityCost ignores unused", ScoreCalculator::score(p), 0, 0);
    }
    // soft 2: facilitySetupCost — one used facility, weight 2.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, /*setupCost*/ 1000, /*capacity*/ 100);
        addConsumer(p, 0, 0, 1, 0);
        checkScore("setupCost used once", ScoreCalculator::score(p), 0, -2000);
    }
    // soft 2: a second consumer on the same facility adds no setup cost.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 1000, 100);
        addConsumer(p, 0, 0, 1, 0);
        addConsumer(p, 0, 0, 1, 0);
        checkScore("setupCost not repeated", ScoreCalculator::score(p), 0, -2000);
    }
    // soft 2: every used facility pays its own setup cost.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 1000, 100);
        addFacility(p, 0, 0, 500, 100);
        addConsumer(p, 0, 0, 1, 0);
        addConsumer(p, 0, 0, 1, 1);
        checkScore("setupCost per used facility", ScoreCalculator::score(p), 0, -3000);
    }
    // soft 2: an unused facility costs no setup, however expensive.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, /*setupCost*/ 5000, /*capacity*/ 100);  // unused
        addFacility(p, 0, 0, /*setupCost*/ 0, /*capacity*/ 100);
        addConsumer(p, 0, 0, 1, 1);
        checkScore("setupCost unused facility (zero)", ScoreCalculator::score(p), 0, 0);
    }
    // soft 3: distanceFromFacilityCost — 0.25 deg = 27750 m, weight 6.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 0, 100);
        addConsumer(p, 0, 0.25, 1, 0);
        checkScore("distance 0.25 deg x weight 6", ScoreCalculator::score(p), 0, -166500);
    }
    // soft 3: Euclidean composition — (0.75, 1.0) -> 1.25 deg = 138750 m.
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 0, 100);
        addConsumer(p, 0.75, 1.0, 1, 0);
        checkScore("distance 3-4-5 triangle", ScoreCalculator::score(p), 0, -832500);
    }
    // soft 3: a consumer standing on its facility costs no distance.
    {
        FacilityLocationProblem p;
        addFacility(p, 0.5, 0.5, 0, 100);
        addConsumer(p, 0.5, 0.5, 1, 0);
        checkScore("distance on the facility (zero)", ScoreCalculator::score(p), 0, 0);
    }
    // Unassigned consumers contribute nothing (no setup, distance, demand).
    {
        FacilityLocationProblem p;
        addFacility(p, 0, 0, 1000, 5);
        addConsumer(p, 0, 0.25, 10);  // unassigned
        checkScore("unassigned contributes nothing", ScoreCalculator::score(p), 0, 0);
    }
    // All three constraints at once, hand-computed:
    //   A(setup 100, cap 10) serves demand 8 + 7 -> hard -5
    //   B(setup 200, cap 50) serves one consumer 0.25 deg away -> 27750 m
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

// -------------------------------------------------------------------------
// Random mid-size instance for the incremental cross-check and the solves.
// Total capacity `slack` times the total demand, spread evenly.
// -------------------------------------------------------------------------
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

// -------------------------------------------------------------------------
// (b) Incremental score == full recompute across a random walk of change and
// swap moves (including unassignments), driven through the Editor so
// the before/set/after hook contract is exercised exactly like in the
// engine.
// -------------------------------------------------------------------------
// Random weights in [0, 40) (some zero) and a random given matrix on `p`.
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

void verifyIncremental(bool weighted = false) {
    std::printf("== (b) Verifying incremental scoring == full recompute%s ==\n",
                weighted ? " (weights + given distances)" : "");
    FacilityLocationProblem p = buildRandomInstance(/*facilities*/ 8,
                                                    /*consumers*/ 40,
                                                    /*seed*/ 7,
                                                    /*demandEach*/ 15,
                                                    /*slack*/ 1);  // tight: over-capacity happens
    if (weighted) weighAndGiveDistances(p, 99);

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
            // ChangeMove; 10% of the time to unassigned (-1), like the
            // construction heuristic's starting state.
            const int consumer = static_cast<int>(rng() % consumerCount);
            const int value = (unit(rng) < 0.10) ? -1 : static_cast<int>(rng() % value_count);
            editor.assign(consumer, value);
        } else {
            // SwapMove.
            const int a = static_cast<int>(rng() % consumerCount);
            const int b = static_cast<int>(rng() % consumerCount);
            const int va = p.consumers[a].facility;
            const int vb = p.consumers[b].facility;
            editor.assign(a, vb);
            editor.assign(b, va);
        }
        // Full recompute on the same assignment.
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

// -------------------------------------------------------------------------
// (c) ScoreChecks::Full solve: the engine cross-checks the incremental score
// against a full reset + recompute after every single move and throws
// ScoreMismatchError on any divergence.
// -------------------------------------------------------------------------
void verifyFullAssertSolve() {
    std::printf("== (c) FULL_ASSERT solve ==\n");
    FacilityLocationProblem p = buildRandomInstance(/*facilities*/ 6,
                                                    /*consumers*/ 20,
                                                    /*seed*/ 11,
                                                    /*demandEach*/ 15,
                                                    /*slack*/ 2);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    // Kick early so the LNS ruin/recreate path also runs under ScoreChecks::Full.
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
        std::printf("  ScoreCorruptionError: %s\n", e.what());
    }
    check(!corrupted, "2s FULL_ASSERT solve without score corruption");
    if (!corrupted) {
        const Score recomputed = ScoreCalculator::score(p);
        check(final.hard == recomputed.hard && std::fabs(final.soft - recomputed.soft) < 1e-9,
              "solver-reported score == full recompute");
    }
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (d) Demo-scale solve: the demo instance shape (30 facilities x 150
// capacity, 60 consumers x 15 demand) must reach 0hard with every consumer
// assigned, well inside a few seconds.
// -------------------------------------------------------------------------
void verifyDemoScaleSolve() {
    std::printf("== (d) Demo-scale solve reaches 0hard ==\n");
    FacilityLocationProblem p = buildRandomInstance(/*facilities*/ 30,
                                                    /*consumers*/ 60,
                                                    /*seed*/ 21,
                                                    /*demandEach*/ 15,
                                                    /*slack*/ 5);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(3);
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

// -------------------------------------------------------------------------
// (e) Parallel multi-start: parallel_solver_count > 1 runs one worker Solver
// per start (rather than the engine's built-in multi-start, which would drop
// the registered CloseFacilityMove), so this guards that the winning copy is
// returned intact and its reported score is the real one.
// -------------------------------------------------------------------------
void verifyParallelSolve() {
    std::printf("== (e) Parallel multi-start solve ==\n");
    FacilityLocationProblem p = buildRandomInstance(/*facilities*/ 20,
                                                    /*consumers*/ 40,
                                                    /*seed*/ 31,
                                                    /*demandEach*/ 15,
                                                    /*slack*/ 4);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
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

// -------------------------------------------------------------------------
// (f) Consumer distance weights and a given distance matrix.
// -------------------------------------------------------------------------
void verifyWeightsAndMatrix() {
    std::printf("== (f) Distance weights and a given distance matrix ==\n");
    {
        // 0.25 deg = 27750 m; weight 2.5 -> 69375 weighted meters.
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
        // llround(1001 x 2.5) = 2503 (2502.5 rounds away from zero).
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

    verifyIncremental(/*weighted*/ true);

    std::printf("== (f) FULL_ASSERT solve with weights + given distances ==\n");
    FacilityLocationProblem solved = buildRandomInstance(6, 30, 11, 15, 2);
    weighAndGiveDistances(solved, 5);
    Solver::Config config;
    config.time_limit = std::chrono::seconds(1);
    config.seed = 5;
    config.score_checks = optimaru::ScoreChecks::Full;
    Solver(config).solve(solved);
    check(solved.score.hard == 0, "weighted FULL_ASSERT solve reaches 0hard");
    std::printf("\n");
}

// OpenFacilityMove (Config::open_facility_moves, off by default): a
// ScoreChecks::Full solve from nothing and then from its own solution (no
// stages, the full share), the score re-checked after every move and undo.
void verifyOpenFacilityMove() {
    std::printf("== OpenFacilityMove under FULL_ASSERT ==\n");
    check(!Solver::Config{}.open_facility_moves, "open_facility_moves is off by default");
    FacilityLocationProblem p = buildRandomInstance(12, 40, 17, 15, 3);
    Solver::Config config;
    config.time_limit = std::chrono::seconds(60);
    config.step_limit = 4000;
    config.seed = 9;
    config.open_facility_moves = true;
    config.custom_move_probability = 0.5;
    config.score_checks = optimaru::ScoreChecks::Full;
    bool corrupted = false;
    try {
        Solver(config).solve(p);
        Solver(config).solve(p);
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  ScoreCorruptionError: %s\n", e.what());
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
    verifyIncremental();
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
