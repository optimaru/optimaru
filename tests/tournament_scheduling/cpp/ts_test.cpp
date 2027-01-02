// Unit tests of the tournament scheduling solver.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "ts/model/domain.hpp"
#include "ts/score/calculation/score_calculator.hpp"
#include "ts/solver.hpp"
#include "ts_fixtures.hpp"

using namespace ts;
using namespace ts_test;

namespace {

void checkScore(const std::string& label, const Score& actual, long expectedHard,
                double expectedSoft) {
    const bool ok = (actual.hard == expectedHard && std::fabs(actual.soft - expectedSoft) < 1e-6);
    std::printf("  [%s] %-44s got=%s expected=%ldhard/%gsoft\n", ok ? "PASS" : "FAIL",
                label.c_str(), actual.str().c_str(), expectedHard, expectedSoft);
    if (!ok) ++failures;
}

// Each constraint by hand, with (6 significant digits, HALF_EVEN):
//   sqrt(1/2)  -> 0.707107   sqrt(2)    -> 1.41421
//   sqrt(2/3)  -> 0.816497   sqrt(10/7) -> 1.19523
// Engine soft = -(medium * 1e6 + soft).
void verifyConstraints() {
    std::printf(
            "== (a) Verifying constraints against hand-computed scores "
            "==\n");

    check(ScoreCalculator::unfairness({}) == 0.0, "unfairness({}) == 0");
    check(ScoreCalculator::unfairness({5}) == 0.0, "unfairness({5}) == 0");
    check(std::fabs(ScoreCalculator::unfairness({3, 2}) - 0.707107) < 1e-12,
          "unfairness({3,2}) == 0.707107");
    check(std::fabs(ScoreCalculator::unfairness({1, 1, 2}) - 0.816497) < 1e-12,
          "unfairness({1,1,2}) == 0.816497");
    check(std::fabs(ScoreCalculator::unfairness({11, 11, 10, 10, 10, 10, 10}) - 1.19523) < 1e-12,
          "unfairness({11,11,10,10,10,10,10}) == 1.19523");

    // teamConflictCost: T0 three times on D0 (3 pairs), T1 on D1 and D2 (0). Medium: loads {3, 2}
    // -> 0.707107. No meetings: a team does not meet itself.
    {
        TournamentSchedule s = makeBase(3, 3);
        addAssignment(s, 0, 0);
        addAssignment(s, 0, 0);
        addAssignment(s, 0, 0);
        addAssignment(s, 1, 1);
        addAssignment(s, 2, 1);
        checkScore("teamConflictCost (basic)", ScoreCalculator::score(s), -3, -707107.0);
    }
    // teamUnavailabilityCost: the penalties (T0, D0) and (T1, D1) both count, T1 twice on D1 is 1
    // hard pair. Medium: loads {1, 3} -> sqrt(2) = 1.41421.
    {
        TournamentSchedule s = makeBase(3, 3);
        addAssignment(s, 0, 0);
        addAssignment(s, 1, 1);
        addAssignment(s, 1, 1);
        addAssignment(s, 2, 1);
        s.unavailabilityPenalties.push_back({0, 0});
        s.unavailabilityPenalties.push_back({1, 1});
        checkScore("teamUnavailabilityCost (basic)", ScoreCalculator::score(s), -3, -1414210.0);
    }
    // A penalty on a day the team does not play: no cost.
    {
        TournamentSchedule s = makeBase(3, 3);
        addAssignment(s, 0, 0);
        s.unavailabilityPenalties.push_back({2, 0});
        checkScore("teamUnavailabilityCost miss", ScoreCalculator::score(s), 0, 0.0);
    }
    // Two facts for one day count twice.
    {
        TournamentSchedule s = makeBase(3, 3);
        addAssignment(s, 0, 0);
        s.unavailabilityPenalties.push_back({0, 0});
        s.unavailabilityPenalties.push_back({0, 0});
        checkScore("teamUnavailabilityCost duplicate facts", ScoreCalculator::score(s), -2, 0.0);
    }
    // assignmentCountImbalanceCost: one assignment each, everything 0.
    {
        TournamentSchedule s = makeBase(3, 3);
        addAssignment(s, 0, 0);
        addAssignment(s, 1, 1);
        addAssignment(s, 2, 2);
        checkScore("assignmentCountImbalanceCost fair", ScoreCalculator::score(s), 0, 0.0);
        // T2 twice, the others once: loads {1, 1, 2} -> 0.816497. Only (T0, T2) meet, on D0: a
        // single pair -> 0.
        addAssignment(s, 0, 2);
        checkScore("assignmentCountImbalanceCost unfair", ScoreCalculator::score(s), 0, -816497.0);
    }
    // confrontationCountImbalanceCost: three teams meet once each on D0, everything 0.
    {
        TournamentSchedule s = makeBase(3, 3);
        addAssignment(s, 0, 0);
        addAssignment(s, 0, 1);
        addAssignment(s, 0, 2);
        checkScore("confrontationCountImbalanceCost even", ScoreCalculator::score(s), 0, 0.0);
        // T2 again on D0: meetings (0,1)=1 (0,2)=2 (1,2)=2 -> 0.816497 soft; loads {1,1,2} ->
        // 0.816497 medium; T2 twice that day -> 1 hard.
        addAssignment(s, 0, 2);
        checkScore("confrontationCountImbalanceCost uneven", ScoreCalculator::score(s), -1,
                   -816497.816497);
    }
    // T0 twice and T1 once on D0 meet twice (a single pair -> unfairness 0); T0's own pair -> 1
    // hard; loads {2, 1} -> 0.707107.
    {
        TournamentSchedule s = makeBase(3, 3);
        addAssignment(s, 0, 0);
        addAssignment(s, 0, 0);
        addAssignment(s, 0, 1);
        checkScore("confrontation multiplicity", ScoreCalculator::score(s), -1, -707107.0);
    }
    // Unassigned assignments cost nothing, on unavailable days too.
    {
        TournamentSchedule s = makeBase(3, 3);
        s.unavailabilityPenalties.push_back({0, 0});
        addAssignment(s, 0, -1);
        addAssignment(s, 0, 1);
        checkScore("unassigned contributes nothing", ScoreCalculator::score(s), 0, 0.0);
    }
    // Pinned assignments are scored like the others.
    {
        TournamentSchedule s = makeBase(3, 3);
        addAssignment(s, 0, 0);
        s.teamAssignments.back().pinned = true;
        addAssignment(s, 0, 0);
        checkScore("pinned assignment still scored", ScoreCalculator::score(s), -1, 0.0);
    }
    std::printf("\n");
}

// The engine checks every move's incremental score against a full recompute and throws
// ScoreMismatchError when they differ.
void verifyFullAssertSolve() {
    std::printf("== (b) FULL_ASSERT solve ==\n");
    TournamentSchedule s = buildRandomInstance(/*teams*/ 5,
                                               /*days*/ 5,
                                               /*perDay*/ 3,
                                               /*seed*/ 11);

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
        check(final.hard == recomputed.hard && std::fabs(final.soft - recomputed.soft) < 1e-9,
              "solver-reported score == full recompute");
    }
    std::printf("\n");
}

// Pinned assignments keep their team, every assignment gets one, and hard is 0.
void verifyPinnedSolve() {
    std::printf("== (c) Pinned assignment survives a solve ==\n");
    TournamentSchedule s = buildRandomInstance(/*teams*/ 6,
                                               /*days*/ 6,
                                               /*perDay*/ 3,
                                               /*seed*/ 21);
    s.teamAssignments[0].team = 3;
    s.teamAssignments[0].pinned = true;

    Solver::Config config;
    config.time_limit = std::chrono::seconds(1);
    config.step_limit = 20000;
    config.seed = 5;
    Solver solver(config);
    solver.solve(s);

    check(s.teamAssignments[0].team == 3, "pinned assignment kept its team");
    bool allAssigned = true;
    for (const TeamAssignment& assignment : s.teamAssignments) {
        if (assignment.team < 0) allAssigned = false;
    }
    check(allAssigned, "every assignment assigned after the solve");
    check(s.score.hard == 0, "small instance reaches 0hard");
    std::printf("\n");
}

// TeamCountMove: 72 assignments over 7 teams are at best at unfairness sqrt(10/7); over 4 teams (18
// each, every pair meets 18 times) the score is 0 on both levels. Getting there empties three
// teams, and every step of change and swap moves on that way is far worse than both ends. Without
// the move the solver stays at -1195232.563480 soft here.
void verifyTeamCountMove() {
    std::printf("== (d) Loaded-team-count macro move ==\n");
    TournamentSchedule s = makeBase(7, 18);
    for (int d = 0; d < 18; ++d) {
        for (int i = 0; i < 4; ++i) addAssignment(s, d);
    }

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.step_limit = 20000;
    config.seed = 42;
    Solver solver(config);
    solver.solve(s);

    std::vector<std::int64_t> loads(s.teamCount(), 0);
    for (const TeamAssignment& assignment : s.teamAssignments) {
        if (assignment.team >= 0) ++loads[assignment.team];
    }
    int loadedTeams = 0;
    for (std::int64_t load : loads) loadedTeams += load > 0 ? 1 : 0;

    check(s.score.hard == 0, "penalty-free instance stays feasible");
    check(loadedTeams == 4, "search empties the teams that unbalance the load (" +
                                    std::to_string(loadedTeams) + " teams loaded)");
    check(s.score.soft == 0.0,
          "reaches the 0hard/0soft optimum (got " + std::to_string(s.score.soft) + ")");
    std::printf("\n");
}

}  // namespace

int main() {
    verifyConstraints();
    verifyFullAssertSolve();
    verifyPinnedSolve();
    verifyTeamCountMove();

    if (failures == 0) {
        std::printf("All tournament-scheduling checks PASSED.\n");
        return 0;
    }
    std::printf("%d tournament-scheduling check(s) FAILED.\n", failures);
    return 1;
}
