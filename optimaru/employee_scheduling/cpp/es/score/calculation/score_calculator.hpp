#ifndef ES_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define ES_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>
#include <set>

#include "es/model/domain.hpp"

namespace es {

// The full recompute at the default constraints: the reference for the default assembly and the
// final score of Solver::solve(schedule). The components use the same static helpers.
class ScoreCalculator {
public:
    static constexpr Minutes MIN_REST_MINUTES = 10 * 60;  // "at least 10 hours"

    static Score score(EmployeeSchedule& schedule);

    // Gives the required skills their bits and sets skillMask, requiredSkillBit, startDay and
    // endDay. score and solve call it every time, because Python can change a schedule in between.
    // Throws std::invalid_argument for a shift without 0 <= start < end up to MAX_DAY, an
    // employeeIndex outside the list, a pinned shift without an employee, a repeated shift id or
    // employee name, and more than 64 distinct required skills.
    static void prepare(EmployeeSchedule& schedule);

    // Minutes of a shift on a day. The day ends one minute before midnight, so a shift that reaches
    // midnight loses its last minute there.
    static Minutes minutesOnDay(const Shift& shift, DayIndex day);

    // The minutes of a shift that fall on `dates`; only its start day and end day are looked at.
    static Minutes overlapWithDates(const Shift& shift, const std::set<DayIndex>& dates);

    // optimaru::unfairness, rounded to six significant figures, half to even.
    static double unfairness(const std::vector<long>& loads);
    // The same from the sum of the loads and the sum of their squares.
    static double unfairnessFromAggregates(std::int64_t sumOfLoads, std::int64_t sumOfSquares,
                                           int itemCount);

private:
    // 1 for a missing skill plus the minutes on unavailable days. 0 for a pinned shift.
    static std::int64_t shiftHardPenalty(const Employee& emp, const Shift& shift);

    // Minutes on desired days minus minutes on undesired days. 0 for a pinned shift.
    static std::int64_t shiftSoftDelta(const Employee& emp, const Shift& shift);

    // For two shifts of one employee: overlap minutes, 1 for the same start day, and the minutes
    // missing to 10 hours of rest. Pinned shifts count.
    static std::int64_t pairHardPenalty(const Shift& a, const Shift& b);
};

}  // namespace es

#endif  // ES_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
