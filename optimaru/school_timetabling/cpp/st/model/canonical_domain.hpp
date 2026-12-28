#ifndef ST_CANONICAL_DOMAIN_HPP
#define ST_CANONICAL_DOMAIN_HPP

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

// The canonical domain: every constraint of the CP-SAT reference
// (benchmarks/school-timetabling/cpsat), under the same names and with the meaning of its
// validate.py.
//
//   - A Lesson is one weekly period of a course; its only variable is the time slot.
//   - Rooms are no variable: rooms of one type are interchangeable, so roomCapacityCost compares
//     the
//     demand with the number of rooms, and the rooms are assigned after the solve.
//   - A parallel group arrives merged: one Lesson per weekly period with the teachers of all
//     sections,
//     the sum of their room demands and one preference unit per member course.
//   - Fixed slots arrive as pinned lessons.
//   - Every forbidden (lesson, slot) pair arrives in Lesson::allowedSlot.
namespace st::canon {

using Score = optimaru::Score;

// One weekly period of a course or a merged parallel group.
struct Lesson {
    std::string id;

    int classGroupId = -1;  // dense class id; the lesson occupies 1 class slot
    int courseKey = -1;     // dense course id; shared by the course's lessons

    // The teachers: two or more in team teaching, those of all sections in a merged lesson. A
    // teacher of two sections is listed twice and clashes with itself.
    std::vector<int> teachers;

    // Rooms needed per special-room type. Empty = none.
    std::vector<int> roomTypeDemand;

    // Per slot, whether the lesson may be there. Empty = everywhere.
    std::vector<char> allowedSlot;

    // One (avoidedPeriodMask, preferredPeriodMask) pair per member course, bit = period - 1, each
    // counted on its own. Empty: prepare() takes the courseKey's masks.
    std::vector<std::pair<std::uint16_t, std::uint16_t>> preferenceUnits;

    // The lessons of one block must be in consecutive periods of one day. -1 = no block.
    int blockGroup = -1;

    // A fixed slot: scored, never moved.
    bool pinned = false;

    int slot = -1;  // decision variable; -1 == unassigned
};

// Slot s is period periodOfSlot[s] of day dayOfSlot[s]. Days may have different lengths: list the
// slots that exist. Periods go up to 16 and days are below 8, because both are bits of a mask.
struct Timetable {
    std::vector<int> dayOfSlot;     // slot -> 0-based day
    std::vector<int> periodOfSlot;  // slot -> 1-based period
    std::vector<Lesson> lessons;

    int teacherCount = 0;  // may be left 0: prepare() derives max id + 1
    int classCount = 0;    // may be left 0: prepare() derives max id + 1

    // Number of rooms per special-room type.
    std::vector<int> roomCapacityByType;

    // Teacher limits, sized by prepare() with the defaults 6 a day, -1 (unlimited) a week and 4 in
    // a row. teacherPreferredFreeDays is a mask of weekdays (bit d).
    std::vector<int> teacherMaxPerDay;
    std::vector<int> teacherMaxPerWeek;
    std::vector<int> teacherMaxConsecutive;
    std::vector<std::uint8_t> teacherPreferredFreeDays;

    // Per courseKey, sized by prepare(): the daily cap (default 1; a block needs at least its size)
    // and the subject's period masks (bit = period - 1; preferred 0 = no preference).
    std::vector<int> courseDailyLimit;
    std::vector<std::uint16_t> courseAvoidedPeriodMask;
    std::vector<std::uint16_t> coursePreferredPeriodMask;

    // The problem's ids, for constraints whose parameters name teachers, classes, subjects or
    // courses: by teacher index, by class index, and per courseKey one per member course. The
    // solver does not read them; a table built by hand may leave them empty.
    std::vector<std::string> teacherIds;
    std::vector<std::string> classIds;
    std::vector<std::vector<std::string>> courseSubjectIds;
    std::vector<std::vector<std::string>> courseIds;

    Score score;

    // Set by ScoreCalculator::prepare().
    bool prepared = false;

    // Filled by prepare():
    int dayCount = 0;
    int maxPeriod = 0;
    int courseCount = 0;
    int roomTypeCount = 0;
    int blockGroupCount = 0;
    // The lessons of each block.
    std::vector<std::vector<int>> blockMembers;
    // day * maxPeriod + (period - 1) -> slot, -1 when there is no such period.
    std::vector<int> slotOfDayPeriod;

    int slotCount() const { return static_cast<int>(dayOfSlot.size()); }
    int slotAt(int day, int period) const {
        return slotOfDayPeriod[static_cast<std::size_t>(day) * maxPeriod + period - 1];
    }
    static bool slotAllowed(const Lesson& lesson, int slot) {
        return lesson.allowedSlot.empty() || lesson.allowedSlot[slot] != 0;
    }
};

}  // namespace st::canon

// Entities are lessons, the variable is Lesson::slot, the values are the slots.
template <>
struct optimaru::SolutionTraits<st::canon::Timetable> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const st::canon::Timetable& t) {
        return static_cast<int>(t.lessons.size());
    }
    static int value_count(const st::canon::Timetable& t) { return t.slotCount(); }
    static int value_of(const st::canon::Timetable& t, int lessonIndex) {
        return t.lessons[lessonIndex].slot;
    }
    static void assign(st::canon::Timetable& t, int lessonIndex, int slot) {
        t.lessons[lessonIndex].slot = slot;
    }
    static bool is_pinned(const st::canon::Timetable& t, int lessonIndex) {
        return t.lessons[lessonIndex].pinned;
    }
};

#endif  // ST_CANONICAL_DOMAIN_HPP
