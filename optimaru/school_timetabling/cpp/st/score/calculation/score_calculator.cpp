#include "st/score/calculation/score_calculator.hpp"

#include <cstddef>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>
#include "optimaru/utils/unique_ids.hpp"
#include "optimaru/utils/value_range.hpp"

namespace st {

void ScoreCalculator::prepare(Timetable& table) {
    if (table.prepared) return;

    // Results are read by id, so every id names one thing.
    optimaru::require_unique_ids(table.lessons, "lesson");
    optimaru::require_values_in_range(table.lessons, &Lesson::slotRoom, table.slotRoomCount(),
                                      "lesson", "slot_room");

    // Dense ids for the teachers, the groups and the (group, subject) pairs.
    std::unordered_map<std::string, int> teacherId;
    std::unordered_map<std::string, int> groupId;
    std::unordered_map<std::string, int> groupSubjectId;
    auto idOf = [](std::unordered_map<std::string, int>& ids, const std::string& key) {
        auto it = ids.find(key);
        if (it != ids.end()) return it->second;
        int id = static_cast<int>(ids.size());
        ids.emplace(key, id);
        return id;
    };
    for (Lesson& lesson : table.lessons) {
        lesson.teacherId = idOf(teacherId, lesson.teacher);
        lesson.groupId = idOf(groupId, lesson.studentGroup);
        // '\x1f' (unit separator) cannot occur in the names, so two pairs never share a key.
        lesson.groupSubjectId = idOf(groupSubjectId, lesson.studentGroup + '\x1f' + lesson.subject);
    }
    table.teacherCount = static_cast<int>(teacherId.size());
    table.groupCount = static_cast<int>(groupId.size());
    table.groupSubjectCount = static_cast<int>(groupSubjectId.size());

    // The next and previous period of the same day.
    const int tsCount = table.timeslotCount();
    std::map<std::pair<int, int>, int> byDayPeriod;
    for (int s = 0; s < tsCount; ++s) {
        byDayPeriod[{table.timeslots[s].day, table.timeslots[s].period}] = s;
    }
    table.nextSlot.assign(tsCount, -1);
    table.prevSlot.assign(tsCount, -1);
    for (int s = 0; s < tsCount; ++s) {
        auto it = byDayPeriod.find({table.timeslots[s].day, table.timeslots[s].period + 1});
        if (it != byDayPeriod.end()) {
            table.nextSlot[s] = it->second;
            table.prevSlot[it->second] = s;
        }
    }

    // Teachers without a lesson have no id and are skipped.
    table.teacherUnavailableFlat.assign(static_cast<std::size_t>(table.teacherCount) * tsCount, 0);
    for (const auto& [teacher, slots] : table.teacherUnavailable) {
        auto it = teacherId.find(teacher);
        if (it == teacherId.end()) continue;
        for (int s : slots) {
            if (s < 0 || s >= tsCount) continue;
            table.teacherUnavailableFlat[static_cast<std::size_t>(it->second) * tsCount + s] = 1;
        }
    }

    table.prepared = true;
}

Score ScoreCalculator::score(Timetable& table) {
    prepare(table);
    Score score;
    const int tsCount = table.timeslotCount();
    const int roomCount = table.roomCount();

    // Lessons per cell: a pair cost is C(n, 2) of a count, a pair of consecutive periods the
    // product of two neighbouring counts.
    std::vector<int> slotRoomCnt(table.slotRoomCount(), 0);
    std::vector<int> teacherSlotCnt(static_cast<std::size_t>(table.teacherCount) * tsCount, 0);
    std::vector<int> groupSlotCnt(static_cast<std::size_t>(table.groupCount) * tsCount, 0);
    std::vector<int> groupSubjectSlotCnt(
            static_cast<std::size_t>(table.groupSubjectCount) * tsCount, 0);
    std::vector<int> teacherLessons(table.teacherCount, 0);
    std::vector<int> teacherRoomCnt(static_cast<std::size_t>(table.teacherCount) * roomCount, 0);

    std::int64_t unavailable = 0;
    for (const Lesson& lesson : table.lessons) {
        if (lesson.slotRoom < 0) continue;  // unassigned: contributes nothing
        const int ts = table.timeslotIndexOf(lesson.slotRoom);
        const int room = table.roomIndexOf(lesson.slotRoom);
        ++slotRoomCnt[lesson.slotRoom];
        ++teacherSlotCnt[static_cast<std::size_t>(lesson.teacherId) * tsCount + ts];
        ++groupSlotCnt[static_cast<std::size_t>(lesson.groupId) * tsCount + ts];
        ++groupSubjectSlotCnt[static_cast<std::size_t>(lesson.groupSubjectId) * tsCount + ts];
        ++teacherLessons[lesson.teacherId];
        ++teacherRoomCnt[static_cast<std::size_t>(lesson.teacherId) * roomCount + room];
        if (teacherUnavailableAt(table, lesson.teacherId, ts))
            ++unavailable;  // teacherUnavailabilityCost
    }

    // The conflicts; a slotRoom value is one (timeslot, room) cell.
    std::int64_t conflicts = 0;
    for (int c : slotRoomCnt) conflicts += pairs(c);     // roomConflictCost
    for (int c : teacherSlotCnt) conflicts += pairs(c);  // teacherConflictCost
    for (int c : groupSlotCnt) conflicts += pairs(c);    // classConflictCost
    score.hard = -(conflicts + unavailable);

    // Pairs in different rooms = all pairs of a teacher - the pairs in one room.
    std::int64_t roomChange = 0;
    for (int t = 0; t < table.teacherCount; ++t) {
        std::int64_t sameRoomPairs = 0;
        for (int r = 0; r < roomCount; ++r) {
            sameRoomPairs += pairs(teacherRoomCnt[static_cast<std::size_t>(t) * roomCount + r]);
        }
        roomChange += pairs(teacherLessons[t]) - sameRoomPairs;
    }

    // Consecutive pairs: count[slot] * count[nextSlot]. teacherTimeEfficiencyCost is a reward.
    std::int64_t adjacentPairs = 0;
    for (int t = 0; t < table.teacherCount; ++t) {
        const std::size_t base = static_cast<std::size_t>(t) * tsCount;
        for (int s = 0; s < tsCount; ++s) {
            const int next = table.nextSlot[s];
            if (next >= 0) {
                adjacentPairs += static_cast<std::int64_t>(teacherSlotCnt[base + s]) *
                                 teacherSlotCnt[base + next];
            }
        }
    }
    std::int64_t subjectRepeat = 0;  // classSubjectRepeatCost
    for (int g = 0; g < table.groupSubjectCount; ++g) {
        const std::size_t base = static_cast<std::size_t>(g) * tsCount;
        for (int s = 0; s < tsCount; ++s) {
            const int next = table.nextSlot[s];
            if (next >= 0) {
                subjectRepeat += static_cast<std::int64_t>(groupSubjectSlotCnt[base + s]) *
                                 groupSubjectSlotCnt[base + next];
            }
        }
    }
    score.soft = static_cast<double>(adjacentPairs - roomChange - subjectRepeat);

    table.score = score;
    return score;
}

}  // namespace st
