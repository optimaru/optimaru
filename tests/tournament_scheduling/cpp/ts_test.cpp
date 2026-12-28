// Unit tests of the tournament scheduling solver.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "ts/model/domain.hpp"
#include "ts/constraints.hpp"
#include "ts/score/calculation/score_calculator.hpp"
#include "ts/solver.hpp"
#include "optimaru/testing/check.hpp"

using namespace ts;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

void checkScore(const std::string& label, const Score& actual, long expectedHard,
                double expectedSoft) {
    const bool ok = (actual.hard == expectedHard && std::fabs(actual.soft - expectedSoft) < 1e-6);
    std::printf("  [%s] %-44s got=%s expected=%ldhard/%gsoft\n", ok ? "PASS" : "FAIL",
                label.c_str(), actual.str().c_str(), expectedHard, expectedSoft);
    if (!ok) ++failures;
}

// `teamCount` teams and `dayCount` days, no assignments yet.
TournamentSchedule makeBase(int teamCount, int dayCount) {
    TournamentSchedule s;
    for (int t = 0; t < teamCount; ++t) s.teams.push_back({"T" + std::to_string(t)});
    for (int d = 0; d < dayCount; ++d) s.days.push_back({d});
    return s;
}

void addAssignment(TournamentSchedule& s, int day, int team = -1) {
    TeamAssignment assignment;
    assignment.id = static_cast<std::int64_t>(s.teamAssignments.size());
    assignment.day = day;
    assignment.indexInDay = 0;
    assignment.team = team;
    s.teamAssignments.push_back(assignment);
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

// A random instance for the incremental check and the solves.
TournamentSchedule buildRandomInstance(int teamCount, int dayCount, int perDay,
                                       std::uint64_t seed) {
    TournamentSchedule s = makeBase(teamCount, dayCount);
    std::mt19937_64 rng(seed);
    std::int64_t id = 0;
    for (int d = 0; d < dayCount; ++d) {
        for (int i = 0; i < perDay; ++i) {
            TeamAssignment assignment;
            assignment.id = id++;
            assignment.day = d;
            assignment.indexInDay = i;
            s.teamAssignments.push_back(assignment);
        }
    }
    const int penaltyCount = teamCount * dayCount / 8;
    while (static_cast<int>(s.unavailabilityPenalties.size()) < penaltyCount) {
        const int team = static_cast<int>(rng() % teamCount);
        const int day = static_cast<int>(rng() % dayCount);
        bool duplicate = false;
        for (const UnavailabilityPenalty& penalty : s.unavailabilityPenalties) {
            if (penalty.team == team && penalty.day == day) duplicate = true;
        }
        if (!duplicate) s.unavailabilityPenalties.push_back({team, day});
    }
    return s;
}

// Random change and swap moves through the engine's Editor, unassignments too: incremental == full
// recompute.
void verifyIncremental() {
    std::printf("== (b) Verifying incremental scoring == full recompute ==\n");
    TournamentSchedule s = buildRandomInstance(/*teams*/ 5,
                                               /*days*/ 6,
                                               /*perDay*/ 3,
                                               /*seed*/ 7);

    DecomposedCalculator calc;
    addDefaultConstraints(calc);
    optimaru::Editor<TournamentSchedule> editor(s, calc);
    TournamentSchedule shadow = s;

    std::mt19937_64 rng(123);
    const int assignmentCount = static_cast<int>(s.teamAssignments.size());
    const int value_count = s.teamCount();
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    int mismatches = 0;
    const int steps = 3000;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
            // A change move; 10% go to unassigned (-1), the construction's starting state.
            const int assignment = static_cast<int>(rng() % assignmentCount);
            const int value = (unit(rng) < 0.10) ? -1 : static_cast<int>(rng() % value_count);
            editor.assign(assignment, value);
        } else {
            const int a = static_cast<int>(rng() % assignmentCount);
            const int b = static_cast<int>(rng() % assignmentCount);
            const int va = s.teamAssignments[a].team;
            const int vb = s.teamAssignments[b].team;
            editor.assign(a, vb);
            editor.assign(b, va);
        }
        // A full recompute on the same teams.
        for (int i = 0; i < assignmentCount; ++i) {
            shadow.teamAssignments[i].team = s.teamAssignments[i].team;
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
    std::printf("== (c) FULL_ASSERT solve ==\n");
    TournamentSchedule s = buildRandomInstance(/*teams*/ 5,
                                               /*days*/ 5,
                                               /*perDay*/ 3,
                                               /*seed*/ 11);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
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
        std::printf("  ScoreCorruptionError: %s\n", e.what());
    }
    check(!corrupted, "2s FULL_ASSERT solve without score corruption");
    if (!corrupted) {
        const Score recomputed = ScoreCalculator::score(s);
        check(final.hard == recomputed.hard && std::fabs(final.soft - recomputed.soft) < 1e-9,
              "solver-reported score == full recompute");
    }
    std::printf("\n");
}

// Pinned assignments keep their team, every assignment gets one, and hard is 0.
void verifyPinnedSolve() {
    std::printf("== (d) Pinned assignment survives a solve ==\n");
    TournamentSchedule s = buildRandomInstance(/*teams*/ 6,
                                               /*days*/ 6,
                                               /*perDay*/ 3,
                                               /*seed*/ 21);
    s.teamAssignments[0].team = 3;
    s.teamAssignments[0].pinned = true;

    Solver::Config config;
    config.time_limit = std::chrono::seconds(1);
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
// Config::team_count_moves the solver stays at -1195232.563480 soft here.
void verifyTeamCountMove() {
    std::printf("== (e) Loaded-team-count macro move ==\n");
    TournamentSchedule s = makeBase(7, 18);
    for (int d = 0; d < 18; ++d) {
        for (int i = 0; i < 4; ++i) addAssignment(s, d);
    }

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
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
    verifyIncremental();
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
