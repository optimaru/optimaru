// Instances and checks shared by the C++ tests.
#ifndef TS_TEST_FIXTURES_HPP
#define TS_TEST_FIXTURES_HPP

#include <cstdint>
#include <random>
#include <string>

#include "ts/model/domain.hpp"
#include "optimaru/testing/check.hpp"

namespace ts_test {

using namespace ts;

using optimaru::testing::check;
using optimaru::testing::failures;

// `teamCount` teams and `dayCount` days, no assignments yet.
inline TournamentSchedule makeBase(int teamCount, int dayCount) {
    TournamentSchedule s;
    for (int t = 0; t < teamCount; ++t) s.teams.push_back({"T" + std::to_string(t)});
    for (int d = 0; d < dayCount; ++d) s.days.push_back({d});
    return s;
}

inline void addAssignment(TournamentSchedule& s, int day, int team = -1) {
    TeamAssignment assignment;
    assignment.id = static_cast<std::int64_t>(s.teamAssignments.size());
    assignment.day = day;
    assignment.indexInDay = 0;
    assignment.team = team;
    s.teamAssignments.push_back(assignment);
}

// A random instance for the incremental check and the solves.
inline TournamentSchedule buildRandomInstance(int teamCount, int dayCount, int perDay,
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

}  // namespace ts_test

#endif  // TS_TEST_FIXTURES_HPP
