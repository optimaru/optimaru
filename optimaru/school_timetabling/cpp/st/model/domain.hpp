#ifndef ST_DOMAIN_HPP
#define ST_DOMAIN_HPP

#include <map>
#include <set>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace st {

// Every term counts whole lessons or pairs, so both levels stay integral.
using Score = optimaru::Score;

// One (day, period) cell, unique within a Timetable. Two periods are consecutive when they are on
// one day and differ by 1.
struct Timeslot {
    int day = 0;     // 0=Mon .. 4=Fri (5=Sat allowed)
    int period = 1;  // 1-based period of the day
};

// `type` is information only.
struct Room {
    std::string name;
    std::string type;
};

// One lesson. The engine has one int variable per entity, so timeslot and room share it: slotRoom =
// timeslotIndex * roomCount + roomIndex (-1 = unassigned). Timetable decodes it.
struct Lesson {
    std::string id;
    std::string subject;
    std::string teacher;
    std::string studentGroup;

    int slotRoom = -1;  // decision variable; -1 == unassigned

    // Scored, never moved.
    bool pinned = false;

    // Filled by ScoreCalculator::prepare(). At the end, so that brace initialisers with the first
    // fields compile.
    int teacherId = -1;
    int groupId = -1;
    int groupSubjectId = -1;  // (studentGroup, subject) pair id
};

struct Timetable {
    std::vector<Timeslot> timeslots;
    std::vector<Room> rooms;
    std::vector<Lesson> lessons;

    // Teacher name -> the timeslot indices the teacher cannot take. A teacher left out is always
    // available.
    std::map<std::string, std::set<int>> teacherUnavailable;

    Score score;

    // Set by ScoreCalculator::prepare().
    bool prepared = false;

    // Filled by ScoreCalculator::prepare():
    int teacherCount = 0;
    int groupCount = 0;
    int groupSubjectCount = 0;
    // The timeslot one period later or earlier on the same day, or -1.
    std::vector<int> nextSlot;
    std::vector<int> prevSlot;
    // teacherUnavailable as teacherId * timeslotCount() + timeslot.
    std::vector<char> teacherUnavailableFlat;

    int timeslotCount() const { return static_cast<int>(timeslots.size()); }
    int roomCount() const { return static_cast<int>(rooms.size()); }
    int slotRoomCount() const { return timeslotCount() * roomCount(); }
    int slotRoomOf(int timeslotIndex, int roomIndex) const {
        return timeslotIndex * roomCount() + roomIndex;
    }
    int timeslotIndexOf(int slotRoom) const { return slotRoom / roomCount(); }
    int roomIndexOf(int slotRoom) const { return slotRoom % roomCount(); }
};

}  // namespace st

// Entities are lessons, the variable is Lesson::slotRoom, the values are the (timeslot, room)
// cells.
template <>
struct optimaru::SolutionTraits<st::Timetable> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const st::Timetable& t) { return static_cast<int>(t.lessons.size()); }
    static int value_count(const st::Timetable& t) { return t.slotRoomCount(); }
    static int value_of(const st::Timetable& t, int lessonIndex) {
        return t.lessons[lessonIndex].slotRoom;
    }
    static void assign(st::Timetable& t, int lessonIndex, int slotRoom) {
        t.lessons[lessonIndex].slotRoom = slotRoom;
    }
    static bool is_pinned(const st::Timetable& t, int lessonIndex) {
        return t.lessons[lessonIndex].pinned;
    }
};

#endif  // ST_DOMAIN_HPP
