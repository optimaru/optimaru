// Sports-league-scheduling unit tests (engine test/ style: check() + non-zero
// exit on any failure):
//   (a) every constraint verified against hand-computed scores (each case
//       isolates its constraint by construction)
//   (b) incremental score == full recompute across a long random walk driven
//       through the engine's Editor protocol (before/set/after)
//   (c) a small instance solved under ScoreChecks::ScoreChecks::Full
//   (d) a double round robin reaches 0hard within a short solve
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "sls/constraints.hpp"
#include "sls/model/domain.hpp"
#include "sls/score/calculation/score_calculator.hpp"
#include "sls/solver.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/testing/check.hpp"

using namespace sls;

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

// Base problem: `teamCount` teams and rounds with the given indices (all
// non-weekend unless flagged later). Distances default to zero (prepare
// fills the matrix); hop tests install dist(a, b) = 10 * (a+1) + (b+1).
LeagueSchedule makeBase(int teamCount, const std::vector<int>& roundIndices) {
    LeagueSchedule s;
    for (int t = 0; t < teamCount; ++t)
        s.teams.push_back({"T" + std::to_string(t), "Team " + std::to_string(t)});
    for (int index : roundIndices) {
        Round round;
        round.index = index;
        s.rounds.push_back(round);
    }
    return s;
}

LeagueSchedule makeBaseContiguous(int teamCount, int roundCount) {
    std::vector<int> indices(roundCount);
    for (int i = 0; i < roundCount; ++i) indices[i] = i;
    return makeBase(teamCount, indices);
}

void useSyntheticDistances(LeagueSchedule& s) {
    const int n = s.teamCount();
    s.distanceToTeam.assign(n, std::vector<int>(n, 0));
    for (int a = 0; a < n; ++a) {
        for (int b = 0; b < n; ++b) {
            if (a != b) s.distanceToTeam[a][b] = 10 * (a + 1) + (b + 1);
        }
    }
}

void addMatch(LeagueSchedule& s, int homeTeam, int awayTeam, int round = -1, bool classic = false) {
    Match match;
    match.id = "M" + std::to_string(s.matches.size());
    match.homeTeam = homeTeam;
    match.awayTeam = awayTeam;
    match.round = round;
    match.classicMatch = classic;
    s.matches.push_back(match);
}

// -------------------------------------------------------------------------
// (a) Each constraint against hand-computed full scores. Every case is
// constructed so the other nine constraints contribute zero (zero distances
// unless the case is about hops; opponents chosen to avoid accidental runs).
// -------------------------------------------------------------------------
void verifyConstraints() {
    std::printf("== (a) Verifying each constraint ==\n");

    // hard 1: teamConflictCost — two matches of one team on the same round
    // index.
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 1);  // unassigned: contributes nothing
        checkScore("teamConflictCost both teams shared", ScoreCalculator::score(s), -1, 0);
    }
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 2, 0);
        checkScore("teamConflictCost one team shared", ScoreCalculator::score(s), -1, 0);
    }
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        addMatch(s, 0, 1, 0);
        addMatch(s, 2, 3, 0);
        checkScore("teamConflictCost disjoint teams", ScoreCalculator::score(s), 0, 0);
    }
    // hard 1: three matches of one team in a round -> C(3,2) pairs.
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 0);
        addMatch(s, 0, 3, 0);
        checkScore("teamConflictCost triple", ScoreCalculator::score(s), -3, 0);
    }

    // hard 2: consecutiveHomeMatchesCost — four consecutive home matches (opponents rotated so no
    // away run forms) -> penalized by the run length 4.
    {
        LeagueSchedule s = makeBaseContiguous(4, 5);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 1);
        addMatch(s, 0, 3, 2);
        addMatch(s, 0, 1, 3);
        addMatch(s, 2, 0);  // unassigned
        checkScore("4 consecutive home matches", ScoreCalculator::score(s), -4, 0);
    }
    {
        LeagueSchedule s = makeBaseContiguous(4, 5);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 1);
        addMatch(s, 0, 3, 2);
        checkScore("3 consecutive home matches ok", ScoreCalculator::score(s), 0, 0);
    }
    {
        LeagueSchedule s = makeBaseContiguous(4, 6);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 1);
        addMatch(s, 0, 3, 3);
        addMatch(s, 0, 1, 4);
        checkScore("home matches split by a gap ok", ScoreCalculator::score(s), 0, 0);
    }
    {
        LeagueSchedule s = makeBaseContiguous(4, 6);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 1);
        addMatch(s, 0, 3, 2);
        addMatch(s, 0, 1, 3);
        addMatch(s, 0, 2, 4);
        checkScore("5 consecutive home matches cost 5", ScoreCalculator::score(s), -5, 0);
    }
    // hard 2 + hard 1: two home matches on one round index count once in the
    // run (the presence of the index is what forms the run), so
    // indices {0, 0, 1, 2} form a length-3 run — no consecutive penalty; only
    // the same-round pair costs one.
    {
        LeagueSchedule s = makeBaseContiguous(4, 4);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 0);
        addMatch(s, 0, 3, 1);
        addMatch(s, 0, 1, 2);
        checkScore("duplicate index collapses in home run", ScoreCalculator::score(s), -1, 0);
    }
    // ... but with a fourth distinct index {0, 0, 1, 2, 3} the run reaches
    // length 4: penalty 4 plus the same-round pair.
    {
        LeagueSchedule s = makeBaseContiguous(4, 5);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 0);
        addMatch(s, 0, 3, 1);
        addMatch(s, 0, 1, 2);
        addMatch(s, 0, 2, 3);
        checkScore("duplicate index run reaching 4", ScoreCalculator::score(s), -5, 0);
    }

    // hard 3: consecutiveAwayMatchesCost — four consecutive away matches
    // (hosts rotated).
    {
        LeagueSchedule s = makeBaseContiguous(4, 5);
        addMatch(s, 1, 0, 0);
        addMatch(s, 2, 0, 1);
        addMatch(s, 3, 0, 2);
        addMatch(s, 1, 0, 3);
        checkScore("4 consecutive away matches", ScoreCalculator::score(s), -4, 0);
    }

    // hard 4: repeatMatchOnNextDayCost — only the round-0 match is followed by its reversed fixture
    // on the next round index.
    {
        LeagueSchedule s = makeBaseContiguous(2, 7);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 0, 1);
        addMatch(s, 0, 1, 4);
        addMatch(s, 1, 0, 6);
        checkScore("repeat match on the next day", ScoreCalculator::score(s), -1, 0);
    }
    // hard 4: once per match — two reversed fixtures on the next index
    // still penalize the match only once.
    {
        LeagueSchedule s = makeBaseContiguous(3, 3);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 0, 1);
        addMatch(s, 1, 0, 1);
        // repeat: 1 (the round-0 match; counted once). teamConflict:
        // the two identical round-1 matches pair up once. away run of team 0 at
        // indices {0? no — team 0 is home at 0} — home0@{0}, away1@{0},
        // home1@{1,1}, away0@{1,1}: 2 items < 4. No hops (zero distances).
        checkScore("repeat counted once per match", ScoreCalculator::score(s), -2, 0);
    }

    // soft 5: startToAwayHopCost — only matches on a round with no previous
    // round index pay dist(away, home).
    {
        LeagueSchedule s = makeBaseContiguous(4, 3);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 1);
        // start: d(1,0) = 21 for the round-0 match only. No other hop fires
        // (no team-sharing across the consecutive rounds; round 2 exists so
        // no end hop).
        checkScore("startToAwayHopCost", ScoreCalculator::score(s), 0, -21);
    }
    // soft 6: homeToAwayHopCost — m2.away == m1.home on consecutive indices pays
    // dist(m1.home, m2.home).
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 2, 0, 1);
        // start: d(1,0)=21. homeToAway: d(0,2)=13. end: d(2,0)=31.
        checkScore("homeToAwayHopCost (+start/end)", ScoreCalculator::score(s), 0, -65);
    }
    // soft 7: awayToAwayHopCost — m2.away == m1.away pays
    // dist(m1.home, m2.home).
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 2, 1, 1);
        // start: d(1,0)=21. awayToAway: d(0,2)=13. end: d(2,1)=32.
        checkScore("awayToAwayHopCost (+start/end)", ScoreCalculator::score(s), 0, -66);
    }
    // soft 8: awayToHomeHopCost — m2.home == m1.away pays
    // dist(m1.home, m1.away).
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 2, 1);
        // start: d(1,0)=21. awayToHome: d(0,1)=12. end: d(1,2)=23.
        checkScore("awayToHomeHopCost (+start/end)", ScoreCalculator::score(s), 0, -56);
    }
    // soft 9: awayToEndHopCost — a single round is both first and last.
    {
        LeagueSchedule s = makeBaseContiguous(4, 1);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 0);  // unassigned: contributes nothing
        // start: d(1,0)=21; end: d(0,1)=12.
        checkScore("awayToEndHopCost on the only round", ScoreCalculator::score(s), 0, -33);
    }
    // Sparse round indices: rounds {0,1,4,6}; a match on index 4 has neither
    // a previous (3) nor a next (5) round, so it pays both boundary hops.
    {
        LeagueSchedule s = makeBase(4, {0, 1, 4, 6});
        useSyntheticDistances(s);
        addMatch(s, 0, 1, /*round position of index 4*/ 2);
        checkScore("sparse indices: both boundary hops", ScoreCalculator::score(s), 0, -33);
    }

    // soft 10: workdayClassicMatchesCost — classic matches off weekends
    // cost 1000 each (two classic matches on plain rounds, one
    // on a weekend round is free).
    {
        LeagueSchedule s = makeBaseContiguous(4, 5);
        s.rounds[1].weekendOrHoliday = true;
        addMatch(s, 0, 1, 0, /*classic*/ true);
        addMatch(s, 2, 3, 1, /*classic*/ true);  // weekend: free
        addMatch(s, 0, 1, 4, /*classic*/ true);
        checkScore("workdayClassicMatchesCost off weekend", ScoreCalculator::score(s), 0, -2000);
    }

    // Round indices far apart (dates written as numbers) score as the same
    // layout numbered 0, 1, 3, 5 and keep the tables small: the calculators
    // index by a dense numbering, not by the index itself.
    {
        auto build = [](const std::vector<int>& indices) {
            LeagueSchedule s = makeBase(4, indices);
            useSyntheticDistances(s);
            addMatch(s, 0, 1, 0);
            addMatch(s, 1, 0, 1);  // the reversed fixture on the next index
            addMatch(s, 2, 3, 1);
            addMatch(s, 0, 2, 2);
            addMatch(s, 1, 3, 3);
            return s;
        };
        LeagueSchedule small = build({0, 1, 3, 5});
        LeagueSchedule dates = build({20261201, 20261202, 20261204, 2000000000});
        const Score expected = ScoreCalculator::score(small);
        const Score actual = ScoreCalculator::score(dates);
        checkScore("date-like round indices score like 0, 1, 3, 5", actual, expected.hard,
                   expected.soft);
        check(expected.hard == -1, "the reversed fixture on the next index still counts");
        check(dates.maxRoundIndex == 5 && dates.roundIndexExists.size() == 6,
              "date-like round indices keep the tables dense");
        ScoreCalculator::prepare(dates);
        DecomposedCalculator calculator;
        addDefaultConstraints(calculator);
        calculator.rebuild(dates);
        check(calculator.score() == actual,
              "the default assembly agrees on date-like round indices");
    }

    // A round outside the rounds list is refused, and so is a schedule whose
    // matches were replaced after the first score (refresh interns them again;
    // their pairId of -1 was an index before).
    {
        LeagueSchedule s = makeBaseContiguous(4, 3);
        addMatch(s, 0, 1, 0);
        ScoreCalculator::score(s);
        s.matches.clear();
        addMatch(s, 2, 3, 0);
        addMatch(s, 3, 2, 1);
        ScoreCalculator::refresh(s);
        checkScore("matches replaced after a score are interned again", ScoreCalculator::score(s),
                   -1, 0);
        s.matches[0].round = 3;
        bool threw = false;
        try {
            ScoreCalculator::score(s);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, "a round past the rounds list is refused");
    }
    std::printf("\n");
}

// -------------------------------------------------------------------------
// Random mid-size instance for the incremental cross-check and the solves.
// -------------------------------------------------------------------------
LeagueSchedule buildRandomInstance(int matchCount, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    LeagueSchedule s = makeBaseContiguous(/*teams*/ 6, /*rounds*/ 10);
    for (Round& round : s.rounds) round.weekendOrHoliday = (rng() % 3) == 0;
    const int n = s.teamCount();
    s.distanceToTeam.assign(n, std::vector<int>(n, 0));
    for (int a = 0; a < n; ++a) {
        for (int b = 0; b < n; ++b) {
            if (a != b) s.distanceToTeam[a][b] = static_cast<int>(rng() % 100);
        }
    }
    for (int i = 0; i < matchCount; ++i) {
        const int home = static_cast<int>(rng() % n);
        int away = static_cast<int>(rng() % (n - 1));
        if (away >= home) ++away;
        addMatch(s, home, away, /*round*/ -1, /*classic*/ (rng() % 5) == 0);
    }
    return s;
}

// -------------------------------------------------------------------------
// (b) The default assembly's score == full recompute across a random walk of
// change and swap moves (including unassignments), driven through the Editor
// so the before/set/after hook contract is exercised exactly like in the
// engine.
// -------------------------------------------------------------------------
void verifyIncremental() {
    std::printf("== (b) Verifying incremental scoring == full recompute ==\n");
    LeagueSchedule s = buildRandomInstance(/*matchCount*/ 40, /*seed*/ 7);

    ScoreCalculator::prepare(s);  // the components require it
    DecomposedCalculator calc;
    addDefaultConstraints(calc);
    // The guided selection's per-match cost, kept up by the shared context.
    RoundBuckets* buckets = calc.shared_context<RoundBuckets>();
    check(buckets != nullptr, "the default assembly has the round buckets");
    buckets->trackMatchCosts(true);
    optimaru::Editor<LeagueSchedule> editor(s, calc);
    LeagueSchedule shadow = s;

    std::mt19937_64 rng(123);
    const int matchCount = s.matchCount();
    const int value_count = s.roundCount();
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    int mismatches = 0;
    int costMismatches = 0;
    const int steps = 3000;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
            // ChangeMove; 10% of the time to unassigned (-1), like the
            // construction heuristic's starting state.
            const int match = static_cast<int>(rng() % matchCount);
            const int value = (unit(rng) < 0.10) ? -1 : static_cast<int>(rng() % value_count);
            editor.assign(match, value);
        } else {
            // SwapMove.
            const int a = static_cast<int>(rng() % matchCount);
            const int b = static_cast<int>(rng() % matchCount);
            const int va = s.matches[a].round;
            const int vb = s.matches[b].round;
            editor.assign(a, vb);
            editor.assign(b, va);
        }
        // Full recompute on the same assignment.
        for (int i = 0; i < matchCount; ++i) shadow.matches[i].round = s.matches[i].round;
        const Score full = ScoreCalculator::score(shadow);
        const Score incremental = editor.score();
        if (full.hard != incremental.hard || std::fabs(full.soft - incremental.soft) > 1e-9) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
        // The per-match guidance signal, summed over all matches, is the
        // (weighted) soft total with the three hop-pair terms counted twice
        // (once per match of each pair).
        const Breakdown b = ScoreCalculator::computeBreakdown(shadow);
        const std::int64_t expectedCost = b.softTotal() +
                                          kSoftWeight<HomeToAwayHopCost> * b.homeToAwayHopCost +
                                          kSoftWeight<AwayToAwayHopCost> * b.awayToAwayHopCost +
                                          kSoftWeight<AwayToHomeHopCost> * b.awayToHomeHopCost;
        double trackedCost = 0.0;
        for (int i = 0; i < matchCount; ++i) trackedCost += buckets->matchCost(i);
        const auto actualCost = static_cast<std::int64_t>(trackedCost);
        if (actualCost != expectedCost && ++costMismatches <= 3) {
            std::printf("  COST MISMATCH @step %d: sum=%lld expected=%lld\n", step,
                        static_cast<long long>(actualCost), static_cast<long long>(expectedCost));
        }
    }
    check(mismatches == 0,
          std::to_string(steps) + " random moves, default assembly == full recompute");
    check(costMismatches == 0, "per-match travel cost tracks the soft breakdown");
    std::printf("\n");
}

// The same per-match cost on a caller's assembly: reweighted, dropped and
// re-levelled constraints count at the weights and levels they are given, and
// a hard unit constraint sends the guidance back to uniform picks.
void verifyPickedMatchCosts() {
    std::printf("== (b2) Per-match cost of a caller's constraints ==\n");
    LeagueSchedule s = buildRandomInstance(/*matchCount*/ 40, /*seed*/ 11);
    ScoreCalculator::prepare(s);
    const auto picksInto = [](DecomposedCalculator& calculator) {
        ConstraintAssembly picks = defaultConstraints();
        picks.weight("awayToAwayHopCost", 3.0)
                .weight("homeToAwayHopCost", 0.0)
                .soft("teamConflictCost")
                .weight("teamConflictCost", 5.0)
                .hard("workdayClassicMatchesCost");
        picks.into(calculator);
    };
    DecomposedCalculator calc;
    picksInto(calc);
    RoundBuckets* buckets = calc.shared_context<RoundBuckets>();
    buckets->trackMatchCosts(true);
    optimaru::Editor<LeagueSchedule> editor(s, calc);

    std::mt19937_64 rng(321);
    int mismatches = 0;
    for (int step = 0; step < 2000; ++step) {
        const int match = static_cast<int>(rng() % s.matches.size());
        editor.assign(match, static_cast<int>(rng() % (s.rounds.size() + 1)) - 1);
        LeagueSchedule shadow = s;
        const Breakdown b = ScoreCalculator::computeBreakdown(shadow);
        const std::int64_t expected =
                b.startToAwayHopCost + b.awayToEndHopCost +
                2 * (3 * b.awayToAwayHopCost + b.awayToHomeHopCost + 5 * b.teamConflictCost);
        double tracked = 0.0;
        for (std::size_t i = 0; i < s.matches.size(); ++i) {
            tracked += buckets->matchCost(static_cast<int>(i));
        }
        if (tracked != static_cast<double>(expected)) ++mismatches;
    }
    check(mismatches == 0, "2000 moves: the cost follows the caller's weights and levels");

    LeagueSchedule solved = buildRandomInstance(/*matchCount*/ 40, /*seed*/ 11);
    Solver::Config config;
    config.seed = 5;
    config.step_limit = 5000;
    config.score_checks = optimaru::ScoreChecks::Full;
    DecomposedCalculator solveCalc;
    picksInto(solveCalc);
    Solver(config).solve(solved, solveCalc);
    check(!solveCalc.shared_context<RoundBuckets>()->tracksMatchCosts(),
          "a guided solve with a hard unit constraint, and the tracking off after it");
    std::printf("\n");
}

// -------------------------------------------------------------------------
// (c) ScoreChecks::Full solve: the engine cross-checks the incremental score
// against a full reset + recompute after every single move and throws
// ScoreMismatchError on any divergence.
// -------------------------------------------------------------------------
void verifyFullAssertSolve() {
    std::printf("== (c) FULL_ASSERT solve ==\n");
    LeagueSchedule s = buildRandomInstance(/*matchCount*/ 24, /*seed*/ 11);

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

// -------------------------------------------------------------------------
// (d) A 6-team double round robin (30 matches, 12 rounds) reaches 0hard.
// -------------------------------------------------------------------------
void verifyFeasibleSolve() {
    std::printf("== (d) Double round robin reaches 0hard ==\n");
    LeagueSchedule s = makeBaseContiguous(/*teams*/ 6, /*rounds*/ 12);
    useSyntheticDistances(s);
    for (int i = 0; i < 6; ++i) {
        for (int j = 0; j < 6; ++j) {
            if (i != j) addMatch(s, i, j);
        }
    }

    Solver::Config config;
    config.time_limit = std::chrono::seconds(5);
    config.seed = 5;
    config.target_score =
            Score{0, -std::numeric_limits<double>::infinity()};  // stop at first feasible
    Solver solver(config);
    solver.solve(s);

    check(s.score.hard == 0, "double round robin reaches 0hard");
    bool allAssigned = true;
    for (const Match& match : s.matches) {
        if (match.round < 0) allAssigned = false;
    }
    check(allAssigned, "every match assigned after the solve");
    std::printf("\n");
}

}  // namespace

int main() {
    verifyConstraints();
    verifyIncremental();
    verifyPickedMatchCosts();
    verifyFullAssertSolve();
    verifyFeasibleSolve();

    if (failures == 0) {
        std::printf("All sports-league-scheduling checks PASSED.\n");
        return 0;
    }
    std::printf("%d sports-league-scheduling check(s) FAILED.\n", failures);
    return 1;
}
