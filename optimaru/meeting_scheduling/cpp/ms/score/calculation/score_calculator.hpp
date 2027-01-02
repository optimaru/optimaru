#ifndef MS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define MS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "ms/model/domain.hpp"

namespace ms {

// What the constraints need: the checks and the lookups. And the default score.
class ScoreCalculator {
public:
    // The score of the default constraints, from nothing. Stored in schedule.score too. Unassigned
    // meetings contribute nothing.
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

    // Checks the schedule and fills the derived tables of MeetingSchedule. Runs once per schedule
    // and must run before scoring. Throws std::invalid_argument for a bad index, a duration below 1
    // or two assignments of one meeting.
    static void prepare(MeetingSchedule& schedule);
};

}  // namespace ms

#endif  // MS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
