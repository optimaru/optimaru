#ifndef ST_SCORE_CALCULATION_CANONICAL_SCORE_CALCULATOR_HPP
#define ST_SCORE_CALCULATION_CANONICAL_SCORE_CALCULATOR_HPP

#include "st/model/bit_ops.hpp"
#include <cstdint>
#include <utility>
#include <vector>

#include "st/model/canonical_domain.hpp"

namespace st::canon {

struct ObjectiveWeights;  // st/score/calculation/objective_weights.hpp

// The raw total of every default constraint, before weight, exponent and level. 0 = no violation.
// The soft ones equal compute_penalties of the CP-SAT reference's validate.py.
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

// The full recompute: the final score of a default solve, and what the tests check the default
// assembly against.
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
class ScoreCalculator {
public:
    // The score with hard at the default weights and soft at `weights` (default: the default
    // weights), also stored in table.score.
    static Score score(Timetable& table);
    static Score score(Timetable& table, const ObjectiveWeights& weights);

    // The raw total of every default constraint.
    static Breakdown computeBreakdown(Timetable& table);

    // Checks the table, fills in the defaults and builds the derived lookups. Does nothing on a
    // table already prepared. Throws std::invalid_argument on invalid input. Scoring and solving
    // call it.
    static void prepare(Timetable& table);

    // Shared with the constraint components.

    // C(n, 2).
    static std::int64_t pairs(std::int64_t n) { return n * (n - 1) / 2; }

    static std::int64_t max0(std::int64_t v) { return v > 0 ? v : 0; }

    // The gaps of one day's busy periods: last - first + 1 - count, 0 for an empty mask.
    static int gapOf(unsigned mask) {
        if (mask == 0) return 0;
        const int hi = 31 - st::bits::clz(mask);
        const int lo = st::bits::ctz(mask);
        return hi - lo + 1 - st::bits::popcount(mask);
    }

    // Over the runs of busy periods of one day: the sum of max(0, length - limit).
    static std::int64_t runExcessOf(unsigned mask, int limit) {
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
    static std::int64_t blockViolation(std::vector<std::pair<int, int>>& dayPeriods,
                                       std::size_t groupSize);
};

}  // namespace st::canon

#endif  // ST_SCORE_CALCULATION_CANONICAL_SCORE_CALCULATOR_HPP
