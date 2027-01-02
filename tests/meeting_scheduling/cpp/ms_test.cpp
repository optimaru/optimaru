// Tests of the default solve; the constraints are in ms_plugin_test.cpp.
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>

#include "ms/constraints.hpp"
#include "ms/model/demo_data.hpp"
#include "ms/model/domain.hpp"
#include "ms/score/calculation/score_calculator.hpp"
#include "ms/solver.hpp"
#include "ms_fixtures.hpp"
#include "optimaru/solution/editor.hpp"

using namespace ms;
using namespace ms_test;

namespace {

// The engine checks every move's incremental score against a full recompute and throws
// ScoreMismatchError when they differ.
void verifyFullAssertSolve() {
    std::printf("== (a) FULL_ASSERT solve ==\n");
    MeetingSchedule s = buildRandomInstance(/*meetingCount*/ 12, /*seed*/ 11);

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
        solver.solve(s);
        final = s.score;
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  ScoreMismatchError: %s\n", e.what());
    }
    check(!corrupted, "FULL_ASSERT solve without score corruption");
    if (!corrupted) {
        const Score recomputed = ScoreCalculator::score(s);
        check(final.hard == recomputed.hard && std::fabs(final.soft - recomputed.soft) < 1e-6,
              "solver-reported score == full recompute");
    }
    std::printf("\n");
}

// Pinned assignments keep their value, and the demo instance reaches hard 0.
void verifyPinnedAndDemoSolve() {
    std::printf("== (b) Pinned assignment + demo solve ==\n");
    MeetingSchedule s = buildRandomInstance(/*meetingCount*/ 8, /*seed*/ 21);
    const int pinnedValue = s.grainRoomOf(/*grainPos*/ 6, /*room*/ 2);
    s.meetingAssignments[0].grainRoom = pinnedValue;
    s.meetingAssignments[0].pinned = true;

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.step_limit = 20000;
    config.seed = 5;
    Solver solver(config);
    solver.solve(s);

    check(s.meetingAssignments[0].grainRoom == pinnedValue, "pinned assignment kept its grainRoom");
    bool allAssigned = true;
    for (const MeetingAssignment& assignment : s.meetingAssignments) {
        if (assignment.grainRoom < 0) allAssigned = false;
    }
    check(allAssigned, "every assignment assigned after the solve");
    check(s.score.hard == 0, "small instance reaches 0hard");

    MeetingSchedule demo = buildDemoData();
    check(demo.people.size() == 20 && demo.timeGrains.size() == 160 && demo.rooms.size() == 3 &&
                  demo.meetings.size() == 24 && demo.meetingAssignments.size() == 24,
          "demo data sizes");
    int with8 = 0;
    int with12 = 0;
    int with16 = 0;
    for (const Meeting& meeting : demo.meetings) {
        with8 += meeting.durationInGrains == 8;
        with12 += meeting.durationInGrains == 12;
        with16 += meeting.durationInGrains == 16;
    }
    check(with8 == 10 && with12 == 7 && with16 == 7, "demo durations: 10x8 + 7x12 + 7x16 grains");

    Solver::Config demoConfig;
    demoConfig.time_limit = std::chrono::seconds(10);
    demoConfig.seed = 1;
    demoConfig.target_score = Score{0, -std::numeric_limits<double>::infinity()};
    Solver demoSolver(demoConfig);
    demoSolver.solve(demo);
    check(demo.score.hard == 0, "demo reaches 0hard within 10s");

    // Without the day-fit starts the solve still gets there.
    MeetingSchedule unguided = buildDemoData();
    Solver::Config unguidedConfig = demoConfig;
    unguidedConfig.day_fit_value_probability = 0.0;
    Solver unguidedSolver(unguidedConfig);
    unguidedSolver.solve(unguided);
    check(unguided.score.hard == 0, "demo reaches 0hard with day-fit guidance disabled");
    std::printf("\n");
}

// Start i searches with seed + i and the best score wins. Step-limited, so the results repeat.
void verifyParallelStarts() {
    std::printf("== (c) Parallel starts ==\n");
    auto solved = [](std::uint64_t seed, int starts) {
        MeetingSchedule s = buildDemoData();
        Solver::Config config;
        config.time_limit = std::chrono::seconds(60);  // the step limit ends the solve
        config.step_limit = 2000;
        config.seed = seed;
        config.parallel_solver_count = starts;
        Solver(config).solve(s);
        return s.score;
    };
    bool returnsTheBest = true;
    bool firstIsAlwaysBest = true;
    for (std::uint64_t seed = 0; seed < 60; seed += 10) {
        const Score first = solved(seed, 1);
        Score best = first;
        for (int start = 1; start < 4; ++start) {
            const Score single = solved(seed + static_cast<std::uint64_t>(start), 1);
            if (single > best) best = single;
        }
        if (!(solved(seed, 4) == best)) returnsTheBest = false;
        if (!(first == best)) firstIsAlwaysBest = false;
    }
    check(returnsTheBest, "four starts return the best of the four single-start solves");
    check(!firstIsAlwaysBest, "the first start is not the best one for every seed");
    std::printf("\n");
}

}  // namespace

int main() {
    verifyFullAssertSolve();
    verifyPinnedAndDemoSolve();
    verifyParallelStarts();

    if (failures == 0) {
        std::printf("All meeting-scheduling checks PASSED.\n");
        return 0;
    }
    std::printf("%d meeting-scheduling check(s) FAILED.\n", failures);
    return 1;
}
