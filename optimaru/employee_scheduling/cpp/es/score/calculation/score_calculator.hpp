#ifndef ES_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define ES_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>
#include <set>

#include "es/model/domain.hpp"

namespace es {

// Prepares a schedule and scores it at the default constraints. The components share
// overlapWithDates and MIN_REST_MINUTES.
class ScoreCalculator {
public:
    static constexpr Minutes MIN_REST_MINUTES = 10 * 60;  // "at least 10 hours"

    // Prepares the schedule, rebuilds the default assembly on it and stores the score in
    // schedule.score.
    static Score score(EmployeeSchedule& schedule);

    // Gives the required skills their bits and sets skillMask, requiredSkillBit, startDay and
    // endDay. score and solve call it every time, because Python can change a schedule in between.
    // Throws std::invalid_argument for a shift without 0 <= start < end up to MAX_DAY, an
    // employeeIndex outside the list, a pinned shift without an employee, a repeated shift id or
    // employee name, and more than 64 distinct required skills.
    static void prepare(EmployeeSchedule& schedule);

    // The minutes of a shift that fall on `dates`; only its start day and end day are looked at.
    static Minutes overlapWithDates(const Shift& shift, const std::set<DayIndex>& dates);

private:
    // Minutes of a shift on a day. The day ends one minute before midnight, so a shift that reaches
    // midnight loses its last minute there.
    static Minutes minutesOnDay(const Shift& shift, DayIndex day);
};

}  // namespace es

#endif  // ES_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
