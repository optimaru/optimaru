#ifndef MS_DOMAIN_HPP
#define MS_DOMAIN_HPP

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/levels.hpp"

namespace ms {

// The engine's score has two levels, so medium (the attendance conflicts of preferred attendees) is
// folded into soft:
//
//   soft = -(mediumPenalty * kMediumScale + softPenalty)
//
// A soft penalty stays far below 1e6 on realistic instances, so medium outweighs it. Both sums are
// integers, so the double is exact up to 2^53. The weight of a medium constraint is in medium
// units.
using Score = optimaru::Score;

constexpr double kMediumScale = 1e6;
constexpr optimaru::MediumFold kMediumFold = optimaru::MediumFold::into_soft(kMediumScale);

constexpr int kGrainLengthInMinutes = 15;

struct Person {
    std::string id;
    std::string fullName;
};

// A 15-minute slot. grainIndex is the unit of durations, overlaps and end times; dayOfYear and
// startingMinuteOfDay place it on the calendar.
struct TimeGrain {
    std::string id;
    int grainIndex = 0;
    int dayOfYear = 0;
    int startingMinuteOfDay = 0;
};

struct Room {
    std::string id;
    std::string name;
    int capacity = 0;
};

// Attendees are indices into MeetingSchedule::people, one per attendance.
struct Meeting {
    std::string id;
    std::string topic;
    int durationInGrains = 1;
    std::vector<int> requiredAttendees;
    std::vector<int> preferredAttendees;
    bool entireGroupMeeting = false;  // informational

    int requiredCapacity() const {
        return static_cast<int>(requiredAttendees.size() + preferredAttendees.size());
    }
};

// The entity. grainRoom is the decision: timeGrainPos * roomCount + roomIndex, where timeGrainPos
// indexes MeetingSchedule::timeGrains (-1 = unassigned). The meeting takes durationInGrains
// consecutive grain indices from there.
struct MeetingAssignment {
    std::string id;
    int meeting = 0;  // index into MeetingSchedule::meetings (1:1)

    int grainRoom = -1;  // -1 = unassigned

    // A pinned assignment is scored but never changes.
    bool pinned = false;
};

// Two meetings (meeting1 < meeting2) with at least one attendee in common, and the numbers of
// attendance pairs that the attendance constraints use. "Forward" is meeting1 -> meeting2.
struct ConflictArc {
    int meeting1 = 0;
    int meeting2 = 0;
    std::int64_t requiredWeight = 0;    // shared required-attendance pairs
    std::int64_t preferredWeight = 0;   // shared preferred-attendance pairs
    std::int64_t reqPrefForward = 0;    // required in m1, preferred in m2
    std::int64_t reqPrefReverse = 0;    // required in m2, preferred in m1
    std::int64_t attendanceWeight = 0;  // any-attendance pairs (room change)
};

// The solution. Every meeting has exactly one assignment; prepare() refuses anything else.
struct MeetingSchedule {
    std::vector<Person> people;
    std::vector<TimeGrain> timeGrains;
    std::vector<Room> rooms;
    std::vector<Meeting> meetings;
    std::vector<MeetingAssignment> meetingAssignments;

    Score score;

    // Set by ScoreCalculator::prepare, which fills the rest once.
    bool prepared = false;

    int grainIndexBase = 0;       // min grainIndex over timeGrains
    int maxDurationInGrains = 1;  // max over meetings (>= 1)
    // The number of grain offsets (grainIndex - grainIndexBase) a meeting may cover, including the
    // ones past the last grain: (max - min grainIndex + 1) + maxDurationInGrains.
    int occupancySpan = 0;
    // The dayOfYear of every TimeGrain at an offset. Empty = no grain there, so a meeting that ends
    // there is in overtime.
    std::vector<std::vector<int>> grainDaysAtOffset;
    // Per room: the largerRoomCapacityCost of a meeting in it.
    std::vector<std::int64_t> largerRoomPenalty;
    std::vector<int> requiredCapacityOf;   // per meeting
    std::vector<int> assignmentOfMeeting;  // meeting -> assignment index (1:1)
    // For the full recompute.
    std::vector<ConflictArc> conflictArcs;
    // Per meeting: (other meeting, attendanceWeight).
    std::vector<std::vector<std::pair<int, std::int64_t>>> roomChangeNeighbors;
    // Attendance pairs within one meeting: not 0 only when it lists a person twice.
    std::vector<std::int64_t> selfRequiredPairs;      // per meeting
    std::vector<std::int64_t> selfPreferredPairs;     // per meeting
    std::vector<std::int64_t> selfRequiredPreferred;  // per meeting

    int timeGrainCount() const { return static_cast<int>(timeGrains.size()); }
    int roomCount() const { return static_cast<int>(rooms.size()); }
    int grainRoomCount() const { return timeGrainCount() * roomCount(); }
    int grainRoomOf(int timeGrainPos, int roomIndex) const {
        return timeGrainPos * roomCount() + roomIndex;
    }
    int timeGrainPosOf(int grainRoom) const { return grainRoom / roomCount(); }
    int roomIndexOf(int grainRoom) const { return grainRoom % roomCount(); }

    int grainCountAtOffset(int offset) const {
        return static_cast<int>(grainDaysAtOffset[offset].size());
    }
    int grainCountAtOffsetOnDay(int offset, int dayOfYear) const {
        int count = 0;
        for (int day : grainDaysAtOffset[offset]) {
            if (day == dayOfYear) ++count;
        }
        return count;
    }
};

}  // namespace ms

// Every assignment's value range is the whole (time grain x room) grid.
template <>
struct optimaru::SolutionTraits<ms::MeetingSchedule> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const ms::MeetingSchedule& s) {
        return static_cast<int>(s.meetingAssignments.size());
    }
    static int value_count(const ms::MeetingSchedule& s) { return s.grainRoomCount(); }
    static int value_of(const ms::MeetingSchedule& s, int assignmentIndex) {
        return s.meetingAssignments[assignmentIndex].grainRoom;
    }
    static void assign(ms::MeetingSchedule& s, int assignmentIndex, int grainRoom) {
        s.meetingAssignments[assignmentIndex].grainRoom = grainRoom;
    }
    static bool is_pinned(const ms::MeetingSchedule& s, int assignmentIndex) {
        return s.meetingAssignments[assignmentIndex].pinned;
    }
};

// Engine soft = soft + medium * 1e6.
template <>
struct optimaru::MediumFoldOf<ms::MeetingSchedule> {
    static constexpr optimaru::MediumFold value = ms::kMediumFold;
};

#endif  // MS_DOMAIN_HPP
