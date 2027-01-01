#ifndef MS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define MS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "ms/model/domain.hpp"

namespace ms {

// The raw cost of every constraint over the whole schedule. Each member has its constraint's
// registry name.
struct Breakdown {
    std::int64_t roomConflictCost = 0;                // overlap grains per room pair
    std::int64_t overtimeCost = 0;                    // sum of lastTimeGrainIndex
    std::int64_t requiredAttendanceConflictCost = 0;  // shared-required grains
    std::int64_t roomCapacityCost = 0;                // requiredCapacity - capacity
    std::int64_t dayCrossingCost = 0;                 // last grains on another day

    // Medium, folded into soft by kMediumFold.
    std::int64_t requiredAndPreferredAttendanceConflictCost = 0;
    std::int64_t preferredAttendanceConflictCost = 0;

    std::int64_t meetingEndTimeCost = 0;       // sum of lastTimeGrainIndex
    std::int64_t consecutiveMeetingsCost = 0;  // back-to-back pairs, no break
    std::int64_t meetingOverlapCost = 0;       // any-meeting overlap grains
    std::int64_t largerRoomCapacityCost = 0;   // capacity of larger rooms
    std::int64_t roomChangeCost = 0;           // attendee room switches

    // The totals at the components' default weights.
    std::int64_t hardTotal() const;
    std::int64_t mediumTotal() const;
    std::int64_t softTotal() const;
};

// The meeting-scheduling score as one full recompute, the reference for the incremental scores.
// Unassigned meetings contribute nothing. The formulas are at the components
// (ms/score/constraint/).
class ScoreCalculator {
public:
    static Score score(MeetingSchedule& schedule);

    // Shared with the constraint components.

    // The overlap of two intervals [start, end) of grain indices.
    static std::int64_t overlapGrains(int start1, int end1, int start2, int end2) {
        const int lo = start1 > start2 ? start1 : start2;
        const int hi = end1 < end2 ? end1 : end2;
        return hi > lo ? hi - lo : 0;
    }

    // By dayOfYear, then startingMinuteOfDay.
    static int compareTimeGrains(const TimeGrain& a, const TimeGrain& b) {
        if (a.dayOfYear != b.dayOfYear) return a.dayOfYear < b.dayOfYear ? -1 : 1;
        if (a.startingMinuteOfDay != b.startingMinuteOfDay)
            return a.startingMinuteOfDay < b.startingMinuteOfDay ? -1 : 1;
        return 0;
    }

    // Runs prepare() first.
    static Breakdown computeBreakdown(MeetingSchedule& schedule);

    // Checks the schedule and fills the derived tables of MeetingSchedule. Runs once per schedule
    // and must run before scoring. Throws std::invalid_argument for a bad index, a duration below 1
    // or two assignments of one meeting.
    static void prepare(MeetingSchedule& schedule);

private:
    // Folds medium into soft with kMediumFold.
    static Score toScore(const Breakdown& breakdown) {
        return kMediumFold.to_engine(-breakdown.hardTotal(),
                                     -static_cast<double>(breakdown.mediumTotal()),
                                     -static_cast<double>(breakdown.softTotal()));
    }
};

}  // namespace ms

#endif  // MS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
