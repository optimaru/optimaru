// Unit tests of the sports league scheduling solver.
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

// `teamCount` teams and rounds with the given indices, none a weekend. All distances are 0; the hop
// tests set dist(a, b) = 10 * (a + 1) + (b + 1).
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

// Full scores by hand. In each case only the constraints named in it cost something.
void verifyConstraints() {
    std::printf("== (a) Verifying each constraint ==\n");

    // A pair counts once, also when it shares both teams.
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 1);  // unassigned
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
    // C(3, 2) pairs.
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 0);
        addMatch(s, 0, 3, 0);
        checkScore("teamConflictCost triple", ScoreCalculator::score(s), -3, 0);
    }

    // The opponents rotate, so that no away run forms.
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
    // Two home matches on one index count once: {0, 0, 1, 2} is a run of 3, so only the pair in
    // round 0 costs.
    {
        LeagueSchedule s = makeBaseContiguous(4, 4);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 0);
        addMatch(s, 0, 3, 1);
        addMatch(s, 0, 1, 2);
        checkScore("duplicate index collapses in home run", ScoreCalculator::score(s), -1, 0);
    }
    // {0, 0, 1, 2, 3} is a run of 4: 4 plus the pair.
    {
        LeagueSchedule s = makeBaseContiguous(4, 5);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 0);
        addMatch(s, 0, 3, 1);
        addMatch(s, 0, 1, 2);
        addMatch(s, 0, 2, 3);
        checkScore("duplicate index run reaching 4", ScoreCalculator::score(s), -5, 0);
    }

    {
        LeagueSchedule s = makeBaseContiguous(4, 5);
        addMatch(s, 1, 0, 0);
        addMatch(s, 2, 0, 1);
        addMatch(s, 3, 0, 2);
        addMatch(s, 1, 0, 3);
        checkScore("4 consecutive away matches", ScoreCalculator::score(s), -4, 0);
    }

    // Only the match in round 0 has its reverse on the next index.
    {
        LeagueSchedule s = makeBaseContiguous(2, 7);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 0, 1);
        addMatch(s, 0, 1, 4);
        addMatch(s, 1, 0, 6);
        checkScore("repeat match on the next day", ScoreCalculator::score(s), -1, 0);
    }
    // Two reversed matches on the next index still count once.
    {
        LeagueSchedule s = makeBaseContiguous(3, 3);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 0, 1);
        addMatch(s, 1, 0, 1);
        // 1 for the repeat and 1 for the two identical matches in round 1.
        checkScore("repeat counted once per match", ScoreCalculator::score(s), -2, 0);
    }

    // Only a round without a previous index costs dist(away, home).
    {
        LeagueSchedule s = makeBaseContiguous(4, 3);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 0, 2, 1);
        // d(1,0) = 21 for round 0. Team 0 is at home in both rounds, so no other hop counts, and
        // round 2 exists, so no end hop.
        checkScore("startToAwayHopCost", ScoreCalculator::score(s), 0, -21);
    }
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 2, 0, 1);
        // Start d(1,0) = 21, home to away d(0,2) = 13, end d(2,0) = 31.
        checkScore("homeToAwayHopCost (+start/end)", ScoreCalculator::score(s), 0, -65);
    }
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 2, 1, 1);
        // Start d(1,0) = 21, away to away d(0,2) = 13, end d(2,1) = 32.
        checkScore("awayToAwayHopCost (+start/end)", ScoreCalculator::score(s), 0, -66);
    }
    {
        LeagueSchedule s = makeBaseContiguous(4, 2);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 2, 1);
        // Start d(1,0) = 21, away to home d(0,1) = 12, end d(1,2) = 23.
        checkScore("awayToHomeHopCost (+start/end)", ScoreCalculator::score(s), 0, -56);
    }
    // The only round is both first and last.
    {
        LeagueSchedule s = makeBaseContiguous(4, 1);
        useSyntheticDistances(s);
        addMatch(s, 0, 1, 0);
        addMatch(s, 1, 0);  // unassigned
        // Start d(1,0) = 21, end d(0,1) = 12.
        checkScore("awayToEndHopCost on the only round", ScoreCalculator::score(s), 0, -33);
    }
    // Index 4 has neither a previous (3) nor a next (5) round, so its match costs both hops.
    {
        LeagueSchedule s = makeBase(4, {0, 1, 4, 6});
        useSyntheticDistances(s);
        addMatch(s, 0, 1, /*round position of index 4*/ 2);
        checkScore("sparse indices: both boundary hops", ScoreCalculator::score(s), 0, -33);
    }

    // Two classic matches on workdays cost 1000 each; the one on the weekend is free.
    {
        LeagueSchedule s = makeBaseContiguous(4, 5);
        s.rounds[1].weekendOrHoliday = true;
        addMatch(s, 0, 1, 0, /*classic*/ true);
        addMatch(s, 2, 3, 1, /*classic*/ true);  // weekend: free
        addMatch(s, 0, 1, 4, /*classic*/ true);
        checkScore("workdayClassicMatchesCost off weekend", ScoreCalculator::score(s), 0, -2000);
    }

    // Indices far apart (dates written as numbers) score like 0, 1, 3, 5 and keep the tables small.
    {
        auto build = [](const std::vector<int>& indices) {
            LeagueSchedule s = makeBase(4, indices);
            useSyntheticDistances(s);
            addMatch(s, 0, 1, 0);
            addMatch(s, 1, 0, 1);  // the reversed match on the next index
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

    // A round outside the list is refused. New matches after a score need refresh(): their pairId
    // is -1.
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

// A random instance for the incremental check and the solves.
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

// Incremental == full recompute over a random walk of changes (to unassigned too) and swaps, made
// through the Editor as the engine does.
void verifyIncremental() {
    std::printf("== (b) Verifying incremental scoring == full recompute ==\n");
    LeagueSchedule s = buildRandomInstance(/*matchCount*/ 40, /*seed*/ 7);

    ScoreCalculator::prepare(s);  // the components require it
    DecomposedCalculator calc;
    addDefaultConstraints(calc);
    // The guidance cost per match.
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
            // A change; 10% of them to unassigned.
            const int match = static_cast<int>(rng() % matchCount);
            const int value = (unit(rng) < 0.10) ? -1 : static_cast<int>(rng() % value_count);
            editor.assign(match, value);
        } else {
            // A swap.
            const int a = static_cast<int>(rng() % matchCount);
            const int b = static_cast<int>(rng() % matchCount);
            const int va = s.matches[a].round;
            const int vb = s.matches[b].round;
            editor.assign(a, vb);
            editor.assign(b, va);
        }
        for (int i = 0; i < matchCount; ++i) shadow.matches[i].round = s.matches[i].round;
        const Score full = ScoreCalculator::score(shadow);
        const Score incremental = editor.score();
        if (full.hard != incremental.hard || std::fabs(full.soft - incremental.soft) > 1e-9) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
        // The guidance costs of all matches add up to the weighted soft total, with the three pair
        // hops counted twice (once per match).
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

// The same guidance cost on a caller's assembly: it uses the weights and levels given there. A hard
// unit constraint that is violated turns the guidance off.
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

// The engine checks every move's incremental score against a full recompute and throws
// ScoreMismatchError when they differ.
void verifyFullAssertSolve() {
    std::printf("== (c) FULL_ASSERT solve ==\n");
    LeagueSchedule s = buildRandomInstance(/*matchCount*/ 24, /*seed*/ 11);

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

// A double round robin of 6 teams (30 matches, 12 rounds).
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
