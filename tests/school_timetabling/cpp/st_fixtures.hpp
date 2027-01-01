// Instances and checks shared by the C++ tests.
#ifndef ST_TEST_FIXTURES_HPP
#define ST_TEST_FIXTURES_HPP

#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "st/model/canonical_domain.hpp"
#include "st/score/calculation/objective_weights.hpp"
#include "optimaru/testing/check.hpp"

namespace st_test {

using namespace st::canon;

using optimaru::testing::check;
using optimaru::testing::failures;

inline void checkCount(const std::string& label, std::int64_t got, std::int64_t expected) {
    const bool ok = got == expected;
    std::printf("  [%s] %-44s got=%lld expected=%lld\n", ok ? "PASS" : "FAIL", label.c_str(),
                static_cast<long long>(got), static_cast<long long>(expected));
    if (!ok) ++failures;
}

inline const ObjectiveWeights kZeroWeights{0, 0, 0, 0, 0, 0};

// An empty grid; the slots are numbered day by day.
inline Timetable makeGrid(const std::vector<int>& periodsPerDay) {
    Timetable t;
    for (int d = 0; d < static_cast<int>(periodsPerDay.size()); ++d) {
        for (int p = 1; p <= periodsPerDay[d]; ++p) {
            t.dayOfSlot.push_back(d);
            t.periodOfSlot.push_back(p);
        }
    }
    return t;
}

// The slot of (day, 1-based period) in makeGrid(); works before prepare().
inline int slotIdx(const std::vector<int>& periodsPerDay, int day, int period) {
    int s = 0;
    for (int d = 0; d < day; ++d) s += periodsPerDay[d];
    return s + period - 1;
}

inline int addLesson(Timetable& t, int classId, int courseKey, std::vector<int> teachers,
                     int slot = -1) {
    Lesson lesson;
    lesson.id = "L" + std::to_string(t.lessons.size());
    lesson.classGroupId = classId;
    lesson.courseKey = courseKey;
    lesson.teachers = std::move(teachers);
    lesson.slot = slot;
    t.lessons.push_back(std::move(lesson));
    return static_cast<int>(t.lessons.size()) - 1;
}

// A random instance with every feature: team teaching, blocks, room demand, period masks, tight
// teacher limits.
inline const std::vector<int> kGridRandom{5, 5, 5, 4};

inline Timetable buildRandomInstance(int courseCount, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    Timetable t = makeGrid(kGridRandom);
    const int slotCount = t.slotCount();
    const int classes = 4;
    const int teachers = 6;
    t.teacherCount = teachers;
    t.classCount = classes;
    t.roomCapacityByType = {1, 2};
    t.teacherMaxPerDay.assign(teachers, 4);
    t.teacherMaxPerWeek.assign(teachers, 9);
    t.teacherMaxConsecutive.assign(teachers, 2);
    t.teacherPreferredFreeDays.assign(teachers, 0);
    t.teacherPreferredFreeDays[0] = 1 << 3;
    t.teacherPreferredFreeDays[3] = 1 << 0;

    int nextBlock = 0;
    for (int c = 0; c < courseCount; ++c) {
        t.courseDailyLimit.push_back(1 + static_cast<int>(rng() % 2));
        t.courseAvoidedPeriodMask.push_back(rng() % 3 == 0 ? 0x0001 : 0);
        t.coursePreferredPeriodMask.push_back(rng() % 3 == 0 ? 0x000E : 0);

        const int classId = static_cast<int>(rng() % classes);
        std::vector<int> teach{static_cast<int>(rng() % teachers)};
        // At least one team and one block in courses 0..2, and more at random.
        if (c == 2 || rng() % 4 == 0)  // team teaching / merged lesson
        {
            teach.push_back((teach[0] + 1 + static_cast<int>(rng() % (teachers - 1))) % teachers);
        }
        const int periods = 2 + static_cast<int>(rng() % 3);
        const int roomType = rng() % 3 == 0 ? static_cast<int>(rng() % 2) : -1;
        const int block = (c < 2 || rng() % 4 == 0) ? nextBlock++ : -1;
        if (block >= 0) t.courseDailyLimit.back() = 2;

        for (int i = 0; i < periods; ++i) {
            const int lesson = addLesson(t, classId, c, teach);
            if (roomType >= 0) {
                t.lessons[lesson].roomTypeDemand.assign(2, 0);
                t.lessons[lesson].roomTypeDemand[roomType] = 1;
            }
            if (block >= 0 && i < 2) t.lessons[lesson].blockGroup = block;
            if (rng() % 3 == 0)  // merged-lesson style multi-unit
            {
                t.lessons[lesson].preferenceUnits = {{static_cast<std::uint16_t>(rng() % 4),
                                                      static_cast<std::uint16_t>(rng() % 8)},
                                                     {static_cast<std::uint16_t>(rng() % 4),
                                                      static_cast<std::uint16_t>(rng() % 8)}};
            }
            if (rng() % 2 == 0)  // per-lesson allowed table with random holes
            {
                std::vector<char> allowed(slotCount, 1);
                for (int s = 0; s < slotCount; ++s) {
                    if (rng() % 8 == 0) allowed[s] = 0;
                }
                t.lessons[lesson].allowedSlot = std::move(allowed);
            }
        }
    }
    return t;
}

// The CP-SAT reference's sample school (its model/sample.py): 34 slots (days of 7, 7, 7, 7
// and 6 periods), 6 classes x 34 weekly periods, 15 teachers, special rooms (2 science labs, a
// music room, an art room, a gym), an art double period per class, a merged group of C11, a
// team-taught English hour and a homeroom hour pinned to Monday period 1.
struct DemoSchool {
    Timetable t;
    std::vector<int> hrLessons;               // pinned, slot 0
    std::vector<std::vector<int>> artBlocks;  // per class: 2 lesson indices
    std::vector<int> mergedTech;              // 2 lesson indices (class C11)
    int teamLesson = -1;
    int nextCourse = 0;
    int nextBlock = 0;
};

inline DemoSchool buildDemoSchool() {
    // Teachers T01..T15 -> 0..14, classes C11, C12, C21, C22, C31, C32 -> 0..5, room types 0 SCI
    // (2), 1 MUS (1), 2 ART (1), 3 GYM (1).
    const std::vector<int> ppd{7, 7, 7, 7, 6};
    DemoSchool d;
    d.t = makeGrid(ppd);
    const int slotCount = d.t.slotCount();
    d.t.teacherCount = 15;
    d.t.classCount = 6;
    d.t.roomCapacityByType = {2, 1, 1, 1};

    d.t.teacherMaxPerWeek.assign(15, -1);
    d.t.teacherMaxPerWeek[0] = 18;   // T01
    d.t.teacherMaxPerWeek[10] = 20;  // T11
    d.t.teacherPreferredFreeDays.assign(15, 0);
    d.t.teacherPreferredFreeDays[3] = 1 << 4;   // T04: Friday
    d.t.teacherPreferredFreeDays[12] = 1 << 4;  // T13: Friday

    // Teacher unavailability, for the allowedSlot tables.
    std::vector<std::vector<char>> teacherAllowed(15, std::vector<char>(slotCount, 1));
    teacherAllowed[1][slotIdx(ppd, 0, 7)] = 0;                                // T02: Mon 7
    teacherAllowed[1][slotIdx(ppd, 1, 7)] = 0;                                // T02: Tue 7
    teacherAllowed[3][slotIdx(ppd, 2, 6)] = 0;                                // T04: Wed 6
    teacherAllowed[3][slotIdx(ppd, 2, 7)] = 0;                                // T04: Wed 7
    for (int p = 1; p <= 6; ++p) teacherAllowed[11][slotIdx(ppd, 4, p)] = 0;  // T12: all of Friday

    auto addCourse = [&](int classId, std::vector<int> teachers, int periods, int dailyLimit,
                         int roomType, std::uint16_t avoided, std::uint16_t preferred, bool block) {
        const int key = d.nextCourse++;
        d.t.courseDailyLimit.push_back(dailyLimit);
        d.t.courseAvoidedPeriodMask.push_back(avoided);
        d.t.coursePreferredPeriodMask.push_back(preferred);
        const int group = block ? d.nextBlock++ : -1;
        std::vector<char> allowed(slotCount, 1);
        for (int teacher : teachers) {
            for (int s = 0; s < slotCount; ++s) {
                if (teacherAllowed[teacher][s] == 0) allowed[s] = 0;
            }
        }
        std::vector<int> made;
        for (int i = 0; i < periods; ++i) {
            const int lesson = addLesson(d.t, classId, key, teachers);
            d.t.lessons[lesson].allowedSlot = allowed;
            d.t.lessons[lesson].blockGroup = group;
            if (roomType >= 0) {
                d.t.lessons[lesson].roomTypeDemand.assign(4, 0);
                d.t.lessons[lesson].roomTypeDemand[roomType] = 1;
            }
            made.push_back(lesson);
        }
        return made;
    };

    // The teacher of each class (C11..C32) per subject.
    const int KOR[6] = {0, 0, 0, 1, 1, 1};
    const int MATH[6] = {2, 2, 2, 3, 3, 3};
    const int ENG[6] = {4, 5, 4, 5, 4, 5};
    const int SCI[6] = {7, 7, 6, 6, 6, 7};
    const int SOC[6] = {8, 8, 9, 9, 8, 9};
    const int TECH[6] = {-1, 13, 13, 14, 13, 14};  // C11 is the merged group
    const int HOMEROOM[6] = {0, 2, 4, 6, 8, 10};

    for (int c = 0; c < 6; ++c) {
        addCourse(c, {KOR[c]}, 5, 1, -1, 0, 0, false);
        addCourse(c, {MATH[c]}, 5, 1, -1, 0, 0x000F, false);  // prefers mornings
        addCourse(c, {ENG[c]}, c == 2 ? 4 : 5, 1, -1, 0, 0, false);
        addCourse(c, {SCI[c]}, 4, 1, /*SCI*/ 0, 0, 0, false);
        addCourse(c, {SOC[c]}, 4, 1, -1, 0, 0, false);
        addCourse(c, {SOC[c]}, 1, 1, -1, 0, 0, false);          // ETH, same teacher
        addCourse(c, {10}, 3, 1, /*GYM*/ 3, 0x0001, 0, false);  // PE, avoids period 1
        addCourse(c, {11}, 2, 1, /*MUS*/ 1, 0, 0, false);
        d.artBlocks.push_back(addCourse(c, {12}, 2, 2, /*ART*/ 2, 0, 0, true));  // 2-period block
        if (c == 0)
            d.mergedTech = addCourse(0, {13, 14}, 2, 1, -1, 0, 0, false);
        else
            addCourse(c, {TECH[c]}, 2, 1, -1, 0, 0, false);
        // Homeroom hour, pinned to Monday period 1.
        const std::vector<int> hr = addCourse(c, {HOMEROOM[c]}, 1, 1, -1, 0, 0, false);
        d.t.lessons[hr[0]].pinned = true;
        d.t.lessons[hr[0]].slot = slotIdx(ppd, 0, 1);
        d.hrLessons.push_back(hr[0]);
    }
    // Team teaching: an English hour of C21 with both teachers.
    d.teamLesson = addCourse(2, {4, 5}, 1, 1, -1, 0, 0, false)[0];
    return d;
}

}  // namespace st_test

#endif  // ST_TEST_FIXTURES_HPP
