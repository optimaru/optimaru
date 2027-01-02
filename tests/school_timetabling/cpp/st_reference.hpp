// The default score counted from nothing, over the whole timetable, without the constraint
// components. A constraint that is on by default has its count and its term here too.
#ifndef ST_TEST_REFERENCE_HPP
#define ST_TEST_REFERENCE_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "st/canonical_constraints.hpp"
#include "st/model/bit_ops.hpp"
#include "st/model/canonical_domain.hpp"
#include "st/score/calculation/canonical_score_calculator.hpp"
#include "st/score/calculation/objective_weights.hpp"
#include "optimaru/score/levels.hpp"

namespace st::canon::reference {

// A component's kDefaultWeight as an integer, for the full recompute in int64.
template <typename Component>
constexpr std::int64_t hardWeight() {
    static_assert(Component::kDefaultLevel == optimaru::Level::Hard,
                  "a hard total term must be a hard constraint");
    static_assert(static_cast<double>(static_cast<std::int64_t>(Component::kDefaultWeight)) ==
                          Component::kDefaultWeight,
                  "the full recompute assumes integral hard weights");
    return static_cast<std::int64_t>(Component::kDefaultWeight);
}

// The raw total of every default constraint, before weight, exponent and level. 0 = no violation.
// The soft ones equal compute_penalties of the CP-SAT reference's validate.py.
//
//   unassignedLessonsCost       lessons without a slot
//   classConflictCost           per (class, slot), C(n, 2)
//   teacherConflictCost         per (teacher, slot), C(n, 2); every teacher of a lesson counts
//   disallowedSlotCost          lessons on a slot their allowedSlot table forbids
//   roomCapacityCost            per (room type, slot), max(0, demand - capacity)
//   courseMaxPeriodsPerDayCost  per (courseKey, day), max(0, lessons - courseDailyLimit)
//   blockAdjacencyCost          per block, blockViolation()
//   teacherMaxPeriodsCost       per (teacher, day), max(0, busy periods - maxPerDay); per teacher,
//                               max(0, busy periods of the week - maxPerWeek)
//   teacherMaxConsecutivePeriodsCost
//                               per (teacher, day), max(0, run - maxConsecutive) over the busy runs
//   teacherGapCost              per (teacher, day), last - first + 1 - busy periods; an unavailable
//                               period between two lessons is a gap too
//   classGapCost                the same per (class, day)
//   teacherWorkdayCost          (teacher, day) pairs with a lesson
//   teacherFreeDayCost          the same on the teacher's preferred free days
//   avoidedPeriodCost           preference units on a period of their avoided mask
//   nonPreferredPeriodCost      preference units off their preferred mask, when it has any
//   fixedSlotsCost, parallelGroupsCost  always 0
struct Breakdown {
    // Hard.
    std::int64_t unassignedLessonsCost = 0;       // lessons with slot == -1
    std::int64_t classConflictCost = 0;           // C(n,2) per (class, slot)
    std::int64_t teacherConflictCost = 0;         // C(n,2) per (teacher, slot)
    std::int64_t disallowedSlotCost = 0;          // lessons outside allowedSlot
    std::int64_t roomCapacityCost = 0;            // demand excess per (type, slot)
    std::int64_t courseMaxPeriodsPerDayCost = 0;  // excess per (course, day)
    std::int64_t blockAdjacencyCost = 0;          // missing adjacencies per group
    // Over maxPerDay and over maxPerWeek.
    std::int64_t teacherMaxPeriodsCost = 0;
    std::int64_t teacherMaxConsecutivePeriodsCost = 0;  // run excess
    // Always 0.
    std::int64_t fixedSlotsCost = 0;
    std::int64_t parallelGroupsCost = 0;

    // Soft.
    std::int64_t teacherGapCost = 0;
    std::int64_t teacherWorkdayCost = 0;
    std::int64_t teacherFreeDayCost = 0;  // worked requested free days
    std::int64_t classGapCost = 0;
    std::int64_t avoidedPeriodCost = 0;
    std::int64_t nonPreferredPeriodCost = 0;

    std::int64_t hardTotal() const;
    double softPenalty(const ObjectiveWeights& weights) const;
    Score toScore(const ObjectiveWeights& weights) const;
};

inline std::int64_t Breakdown::hardTotal() const {
    return hardWeight<UnassignedLessonsCost>() * unassignedLessonsCost +
           hardWeight<ClassConflictCost>() * classConflictCost +
           hardWeight<TeacherConflictCost>() * teacherConflictCost +
           hardWeight<DisallowedSlotCost>() * disallowedSlotCost +
           hardWeight<RoomCapacityCost>() * roomCapacityCost +
           hardWeight<CourseMaxPeriodsPerDayCost>() * courseMaxPeriodsPerDayCost +
           hardWeight<BlockAdjacencyCost>() * blockAdjacencyCost +
           hardWeight<TeacherMaxPeriodsCost>() * teacherMaxPeriodsCost +
           hardWeight<TeacherMaxConsecutivePeriodsCost>() * teacherMaxConsecutivePeriodsCost +
           hardWeight<FixedSlotsCost>() * fixedSlotsCost +
           hardWeight<ParallelGroupsCost>() * parallelGroupsCost;
}

inline double Breakdown::softPenalty(const ObjectiveWeights& w) const {
    return w.teacherGapCost * static_cast<double>(teacherGapCost) +
           w.teacherWorkdayCost * static_cast<double>(teacherWorkdayCost) +
           w.teacherFreeDayCost * static_cast<double>(teacherFreeDayCost) +
           w.classGapCost * static_cast<double>(classGapCost) +
           w.avoidedPeriodCost * static_cast<double>(avoidedPeriodCost) +
           w.nonPreferredPeriodCost * static_cast<double>(nonPreferredPeriodCost);
}

inline Score Breakdown::toScore(const ObjectiveWeights& w) const {
    return {-hardTotal(), optimaru::without_negative_zero(-softPenalty(w))};
}

// C(n, 2).
inline std::int64_t pairs(std::int64_t n) { return n * (n - 1) / 2; }

inline std::int64_t max0(std::int64_t v) { return v > 0 ? v : 0; }

// The gaps of one day's busy periods: last - first + 1 - count, 0 for an empty mask.
inline int gapOf(unsigned mask) {
    if (mask == 0) return 0;
    const int hi = 31 - st::bits::clz(mask);
    const int lo = st::bits::ctz(mask);
    return hi - lo + 1 - st::bits::popcount(mask);
}

// Over the runs of busy periods of one day: the sum of max(0, length - limit).
inline std::int64_t runExcessOf(unsigned mask, int limit) {
    std::int64_t excess = 0;
    while (mask != 0) {
        mask >>= st::bits::ctz(mask);          // skip to the next run
        const int run = st::bits::ctz(~mask);  // its length
        if (run > limit) excess += run - limit;
        mask >>= run;
    }
    return excess;
}

// The cost of one block with k of its groupSize lessons assigned, at `dayPeriods` (sorted in
// place): (k - 1) minus the pairs of consecutive periods on one day, plus one per missing
// lesson. Without that charge a single placed lesson of a block would cost nothing. 0 when no
// lesson is assigned: unassignedLessonsCost charges for those.
inline std::int64_t blockViolation(std::vector<std::pair<int, int>>& dayPeriods,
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

inline Breakdown count(Timetable& table) {
    ScoreCalculator::prepare(table);
    Breakdown b;
    const int slotCount = table.slotCount();
    const int dayCount = table.dayCount;

    std::vector<int> classSlotCnt(static_cast<std::size_t>(table.classCount) * slotCount, 0);
    std::vector<int> teacherSlotCnt(static_cast<std::size_t>(table.teacherCount) * slotCount, 0);
    std::vector<int> roomDemand(static_cast<std::size_t>(table.roomTypeCount) * slotCount, 0);
    std::vector<int> courseDayCnt(static_cast<std::size_t>(table.courseCount) * dayCount, 0);
    std::vector<std::uint16_t> teacherDayMask(
            static_cast<std::size_t>(table.teacherCount) * dayCount, 0);
    std::vector<std::uint16_t> classDayMask(static_cast<std::size_t>(table.classCount) * dayCount,
                                            0);

    for (const Lesson& lesson : table.lessons) {
        if (lesson.slot < 0) {
            ++b.unassignedLessonsCost;
            continue;
        }
        const int s = lesson.slot;
        const int day = table.dayOfSlot[s];
        const std::uint16_t bit = static_cast<std::uint16_t>(1U << (table.periodOfSlot[s] - 1));

        if (lesson.allowedSlot[s] == 0) ++b.disallowedSlotCost;

        classSlotCnt[static_cast<std::size_t>(lesson.classGroupId) * slotCount + s] += 1;
        classDayMask[static_cast<std::size_t>(lesson.classGroupId) * dayCount + day] |= bit;
        for (int t : lesson.teachers) {
            teacherSlotCnt[static_cast<std::size_t>(t) * slotCount + s] += 1;
            teacherDayMask[static_cast<std::size_t>(t) * dayCount + day] |= bit;
        }
        for (int type = 0; type < table.roomTypeCount; ++type) {
            roomDemand[static_cast<std::size_t>(type) * slotCount + s] +=
                    lesson.roomTypeDemand[type];
        }
        courseDayCnt[static_cast<std::size_t>(lesson.courseKey) * dayCount + day] += 1;

        // Every member course of a merged lesson counts.
        for (const auto& [avoided, preferred] : lesson.preferenceUnits) {
            if ((avoided & bit) != 0) ++b.avoidedPeriodCost;
            if (preferred != 0 && (preferred & bit) == 0) ++b.nonPreferredPeriodCost;
        }
    }

    for (int c : classSlotCnt) b.classConflictCost += pairs(c);
    for (int c : teacherSlotCnt) b.teacherConflictCost += pairs(c);

    for (int type = 0; type < table.roomTypeCount; ++type) {
        const int capacity = table.roomCapacityByType[type];
        const std::size_t base = static_cast<std::size_t>(type) * slotCount;
        for (int s = 0; s < slotCount; ++s)
            b.roomCapacityCost += max0(roomDemand[base + s] - capacity);
    }

    for (int course = 0; course < table.courseCount; ++course) {
        const int limit = table.courseDailyLimit[course];
        const std::size_t base = static_cast<std::size_t>(course) * dayCount;
        for (int day = 0; day < dayCount; ++day)
            b.courseMaxPeriodsPerDayCost += max0(courseDayCnt[base + day] - limit);
    }

    std::vector<std::pair<int, int>> dayPeriods;
    for (const std::vector<int>& members : table.blockMembers) {
        dayPeriods.clear();
        for (int i : members) {
            const int s = table.lessons[i].slot;
            if (s >= 0) dayPeriods.emplace_back(table.dayOfSlot[s], table.periodOfSlot[s]);
        }
        b.blockAdjacencyCost += blockViolation(dayPeriods, members.size());
    }

    for (int t = 0; t < table.teacherCount; ++t) {
        const std::size_t base = static_cast<std::size_t>(t) * dayCount;
        int weekly = 0;
        for (int day = 0; day < dayCount; ++day) {
            const unsigned mask = teacherDayMask[base + day];
            if (mask == 0) continue;
            const int busy = st::bits::popcount(mask);
            weekly += busy;
            b.teacherMaxPeriodsCost += max0(busy - table.teacherMaxPerDay[t]);
            b.teacherMaxConsecutivePeriodsCost += runExcessOf(mask, table.teacherMaxConsecutive[t]);
            b.teacherGapCost += gapOf(mask);
            ++b.teacherWorkdayCost;
            if ((table.teacherPreferredFreeDays[t] & (1U << day)) != 0) ++b.teacherFreeDayCost;
        }
        if (table.teacherMaxPerWeek[t] >= 0) {
            b.teacherMaxPeriodsCost += max0(weekly - table.teacherMaxPerWeek[t]);
        }
    }

    for (std::uint16_t mask : classDayMask) b.classGapCost += gapOf(mask);

    // fixedSlotsCost and parallelGroupsCost stay 0.

    return b;
}

inline Score score(Timetable& table, const ObjectiveWeights& weights = {}) {
    return count(table).toScore(weights);
}

}  // namespace st::canon::reference

#endif  // ST_TEST_REFERENCE_HPP
