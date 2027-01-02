#include "st/canonical_constraints.hpp"
#include "st/score/calculation/canonical_score_calculator.hpp"
#include "st/score/calculation/objective_weights.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include "optimaru/utils/unique_ids.hpp"

namespace st::canon {

namespace {

void fail(const std::string& message) {
    throw std::invalid_argument("st::canon::prepare: " + message);
}

}  // namespace

std::int64_t ScoreCalculator::blockViolation(std::vector<std::pair<int, int>>& dayPeriods,
                                             std::size_t groupSize) {
    if (dayPeriods.empty()) return 0;  // nothing placed: unassignedLessonsCost charges for it
    const std::int64_t missing = static_cast<std::int64_t>(
            groupSize > dayPeriods.size() ? groupSize - dayPeriods.size() : 0);
    if (dayPeriods.size() < 2) return missing;
    std::sort(dayPeriods.begin(), dayPeriods.end());
    std::int64_t adjacent = 0;
    for (std::size_t i = 1; i < dayPeriods.size(); ++i) {
        if (dayPeriods[i].first == dayPeriods[i - 1].first &&
            dayPeriods[i].second == dayPeriods[i - 1].second + 1) {
            ++adjacent;
        }
    }
    return static_cast<std::int64_t>(dayPeriods.size()) - 1 - adjacent + missing;
}

void ScoreCalculator::prepare(Timetable& table) {
    if (table.prepared) return;

    // Results are read by id, so every id names one thing.
    optimaru::require_unique_ids(table.lessons, "lesson");

    const int slotCount = table.slotCount();
    if (table.periodOfSlot.size() != table.dayOfSlot.size())
        fail("dayOfSlot and periodOfSlot must have the same length");

    // The number of days and periods, and the ranges.
    table.dayCount = 0;
    table.maxPeriod = 0;
    for (int s = 0; s < slotCount; ++s) {
        const int day = table.dayOfSlot[s];
        const int period = table.periodOfSlot[s];
        if (day < 0) fail("dayOfSlot must be >= 0");
        if (period < 1) fail("periodOfSlot must be >= 1 (1-based period of the day)");
        table.dayCount = std::max(table.dayCount, day + 1);
        table.maxPeriod = std::max(table.maxPeriod, period);
    }
    if (table.maxPeriod > 16) fail("periods per day must fit a 16-bit mask (period <= 16)");
    if (table.dayCount > 8) fail("days must fit an 8-bit mask (day < 8)");

    // (day, period) -> slot; a repeated pair is refused.
    table.slotOfDayPeriod.assign(static_cast<std::size_t>(table.dayCount) * table.maxPeriod, -1);
    for (int s = 0; s < slotCount; ++s) {
        int& cell = table.slotOfDayPeriod[static_cast<std::size_t>(table.dayOfSlot[s]) *
                                                  table.maxPeriod +
                                          table.periodOfSlot[s] - 1];
        if (cell != -1) fail("duplicate (day, period) slot");
        cell = s;
    }

    // The id ranges from the lessons.
    int maxTeacher = table.teacherCount - 1;
    int maxClass = table.classCount - 1;
    int maxCourse = static_cast<int>(table.courseDailyLimit.size()) - 1;
    maxCourse = std::max(maxCourse, static_cast<int>(table.courseAvoidedPeriodMask.size()) - 1);
    maxCourse = std::max(maxCourse, static_cast<int>(table.coursePreferredPeriodMask.size()) - 1);
    int maxBlockGroup = -1;
    std::size_t maxRoomTypes = table.roomCapacityByType.size();
    for (const Lesson& lesson : table.lessons) {
        if (lesson.classGroupId < 0) fail("lesson '" + lesson.id + "' needs a classGroupId");
        if (lesson.courseKey < 0) fail("lesson '" + lesson.id + "' needs a courseKey");
        if (lesson.slot >= slotCount)
            fail("lesson '" + lesson.id + "' assigned outside the slot range");
        if (!lesson.allowedSlot.empty() &&
            static_cast<int>(lesson.allowedSlot.size()) != slotCount) {
            fail("lesson '" + lesson.id + "' allowedSlot must be empty or sized slotCount");
        }
        for (int t : lesson.teachers) {
            if (t < 0) fail("lesson '" + lesson.id + "' has a negative teacher id");
            maxTeacher = std::max(maxTeacher, t);
        }
        maxClass = std::max(maxClass, lesson.classGroupId);
        maxCourse = std::max(maxCourse, lesson.courseKey);
        maxBlockGroup = std::max(maxBlockGroup, lesson.blockGroup);
        maxRoomTypes = std::max(maxRoomTypes, lesson.roomTypeDemand.size());
    }
    table.teacherCount = maxTeacher + 1;
    table.classCount = maxClass + 1;
    table.courseCount = maxCourse + 1;
    table.blockGroupCount = maxBlockGroup + 1;
    table.roomTypeCount = static_cast<int>(maxRoomTypes);

    // The defaults of the CP-SAT reference: 6 periods a day and 4 in a row per teacher, no weekly
    // limit, 1 period a day per course.
    table.teacherMaxPerDay.resize(table.teacherCount, 6);
    table.teacherMaxPerWeek.resize(table.teacherCount, -1);
    table.teacherMaxConsecutive.resize(table.teacherCount, 4);
    table.teacherPreferredFreeDays.resize(table.teacherCount, 0);
    table.courseDailyLimit.resize(table.courseCount, 1);
    table.courseAvoidedPeriodMask.resize(table.courseCount, 0);
    table.coursePreferredPeriodMask.resize(table.courseCount, 0);
    table.roomCapacityByType.resize(table.roomTypeCount, 0);

    // Per-lesson vectors at their full size.
    for (Lesson& lesson : table.lessons) {
        lesson.roomTypeDemand.resize(table.roomTypeCount, 0);
        if (lesson.allowedSlot.empty()) lesson.allowedSlot.assign(slotCount, 1);
        // One unit from the courseKey's masks. Merged lessons bring one per member course.
        if (lesson.preferenceUnits.empty()) {
            lesson.preferenceUnits.emplace_back(table.courseAvoidedPeriodMask[lesson.courseKey],
                                                table.coursePreferredPeriodMask[lesson.courseKey]);
        }
    }

    table.blockMembers.assign(table.blockGroupCount, {});
    for (int i = 0; i < static_cast<int>(table.lessons.size()); ++i) {
        const int group = table.lessons[i].blockGroup;
        if (group >= 0) table.blockMembers[group].push_back(i);
    }

    table.prepared = true;
}

Score ScoreCalculator::score(Timetable& table) { return score(table, ObjectiveWeights{}); }

Score ScoreCalculator::score(Timetable& table, const ObjectiveWeights& weights) {
    prepare(table);
    DecomposedCalculator calculator;
    defaultConstraints(weights).into(calculator);
    calculator.rebuild(table);
    table.score = calculator.score();
    return table.score;
}

}  // namespace st::canon
