// Instances and checks shared by the C++ tests.
#ifndef MS_TEST_FIXTURES_HPP
#define MS_TEST_FIXTURES_HPP

#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "ms/constraints.hpp"
#include "ms/model/domain.hpp"
#include "ms/solver.hpp"
#include "optimaru/testing/check.hpp"

namespace ms_test {

using namespace ms;

using optimaru::testing::check;
using optimaru::testing::failures;

// `days` x `grainsPerDay` consecutive time grains (grainIndex from 0, dayOfYear from 100, from
// 08:00) and one room per capacity. No meetings yet.
inline MeetingSchedule makeBase(int days, int grainsPerDay, const std::vector<int>& roomCapacities,
                                int personCount = 4) {
    MeetingSchedule s;
    for (int p = 0; p < personCount; ++p) s.people.push_back({"P" + std::to_string(p), "Person"});
    int index = 0;
    for (int d = 0; d < days; ++d) {
        for (int g = 0; g < grainsPerDay; ++g) {
            s.timeGrains.push_back({std::to_string(index), index, 100 + d, 8 * 60 + 15 * g});
            ++index;
        }
    }
    for (std::size_t r = 0; r < roomCapacities.size(); ++r) {
        s.rooms.push_back({"R" + std::to_string(r), "Room", roomCapacities[r]});
    }
    return s;
}

// A meeting and its assignment; grainPos < 0 leaves it unassigned.
inline void addMeeting(MeetingSchedule& s, int durationInGrains, const std::vector<int>& required,
                       const std::vector<int>& preferred, int grainPos = -1, int roomIndex = 0) {
    Meeting meeting;
    meeting.id = std::to_string(s.meetings.size());
    meeting.topic = "M" + meeting.id;
    meeting.durationInGrains = durationInGrains;
    meeting.requiredAttendees = required;
    meeting.preferredAttendees = preferred;
    s.meetings.push_back(meeting);

    MeetingAssignment assignment;
    assignment.id = meeting.id;
    assignment.meeting = static_cast<int>(s.meetings.size()) - 1;
    assignment.grainRoom = grainPos < 0 ? -1 : s.grainRoomOf(grainPos, roomIndex);
    s.meetingAssignments.push_back(assignment);
}

// A random instance for the incremental check and the solves.
inline MeetingSchedule buildRandomInstance(int meetingCount, std::uint64_t seed) {
    MeetingSchedule s = makeBase(/*days*/ 2, /*grainsPerDay*/ 14, {8, 5, 3}, /*people*/ 8);
    std::mt19937_64 rng(seed);
    for (int i = 0; i < meetingCount; ++i) {
        const int duration = 1 + static_cast<int>(rng() % 6);
        std::vector<int> required;
        std::vector<int> preferred;
        const int requiredCount = 1 + static_cast<int>(rng() % 3);
        for (int k = 0; k < requiredCount; ++k) {
            const int person = static_cast<int>(rng() % s.people.size());
            bool duplicate = false;
            for (int existing : required) duplicate = duplicate || existing == person;
            if (!duplicate) required.push_back(person);
        }
        const int preferredCount = static_cast<int>(rng() % 3);
        for (int k = 0; k < preferredCount; ++k) {
            const int person = static_cast<int>(rng() % s.people.size());
            bool duplicate = false;
            for (int existing : preferred) duplicate = duplicate || existing == person;
            for (int existing : required) duplicate = duplicate || existing == person;
            if (!duplicate) preferred.push_back(person);
        }
        addMeeting(s, duration, required, preferred);
    }
    return s;
}

// Every constraint, one that is off by default at weight 1 so that a wrong delta shows.
inline void assembleAll(DecomposedCalculator& calculator) {
    ConstraintAssembly assembly = defaultConstraints();
    for (const auto& row : defaultConstraints().info())
        if (!row.default_enabled) assembly.weight(row.name, 1.0);
    assembly.into(calculator);
}

// Every move of move/custom/, one that is off by default too.
inline void turnOnEveryMove(Solver::Config& config) {
    CatalogMoves::for_each(
            [&](auto tag) { config.own_moves.template on<typename decltype(tag)::type>() = true; });
}

}  // namespace ms_test

#endif  // MS_TEST_FIXTURES_HPP
