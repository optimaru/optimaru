// Instances and checks shared by the C++ tests.
#ifndef SLS_TEST_FIXTURES_HPP
#define SLS_TEST_FIXTURES_HPP

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "sls/constraints.hpp"
#include "sls/model/domain.hpp"
#include "sls/solver.hpp"
#include "optimaru/testing/check.hpp"

namespace sls_test {

using namespace sls;

using optimaru::testing::check;
using optimaru::testing::failures;

inline void checkScore(const std::string& label, const Score& actual, long long expectedHard,
                       double expectedSoft) {
    const bool ok = (actual.hard == expectedHard && std::fabs(actual.soft - expectedSoft) < 1e-9);
    std::printf("  [%s] %-46s got=%s expected=%lldhard/%gsoft\n", ok ? "PASS" : "FAIL",
                label.c_str(), actual.str().c_str(), expectedHard, expectedSoft);
    if (!ok) ++failures;
}

// `teamCount` teams and rounds with the given indices, none a weekend. All distances are 0; the hop
// tests set dist(a, b) = 10 * (a + 1) + (b + 1).
inline LeagueSchedule makeBase(int teamCount, const std::vector<int>& roundIndices) {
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

inline LeagueSchedule makeBaseContiguous(int teamCount, int roundCount) {
    std::vector<int> indices(roundCount);
    for (int i = 0; i < roundCount; ++i) indices[i] = i;
    return makeBase(teamCount, indices);
}

inline void useSyntheticDistances(LeagueSchedule& s) {
    const int n = s.teamCount();
    s.distanceToTeam.assign(n, std::vector<int>(n, 0));
    for (int a = 0; a < n; ++a) {
        for (int b = 0; b < n; ++b) {
            if (a != b) s.distanceToTeam[a][b] = 10 * (a + 1) + (b + 1);
        }
    }
}

inline void addMatch(LeagueSchedule& s, int homeTeam, int awayTeam, int round = -1,
                     bool classic = false) {
    Match match;
    match.id = "M" + std::to_string(s.matches.size());
    match.homeTeam = homeTeam;
    match.awayTeam = awayTeam;
    match.round = round;
    match.classicMatch = classic;
    s.matches.push_back(match);
}

// A random instance for the incremental check and the solves.
inline LeagueSchedule buildRandomInstance(int matchCount, std::uint64_t seed) {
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

// Every constraint, one that is off by default at weight 1 so that a wrong delta shows.
inline ConstraintAssembly everyConstraint() {
    ConstraintAssembly assembly = defaultConstraints();
    for (const auto& row : defaultConstraints().info())
        if (!row.default_enabled) assembly.weight(row.name, 1.0);
    return assembly;
}

// Every move of move/custom/, one that is off by default too.
inline void turnOnEveryMove(Solver::Config& config) {
    CatalogMoves::for_each(
            [&](auto tag) { config.own_moves.template on<typename decltype(tag)::type>() = true; });
}

}  // namespace sls_test

#endif  // SLS_TEST_FIXTURES_HPP
