#ifndef ST_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define ST_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>

#include "st/model/domain.hpp"

namespace st {

// The full recompute of the quickstart model: the final score of a solve, and what the tests check
// the constraints of constraints.hpp against. Unassigned lessons contribute nothing.
//
//   hard  roomConflictCost            pairs of lessons in one timeslot and room
//         teacherConflictCost         pairs of a teacher's lessons in one timeslot
//         classConflictCost           pairs of a group's lessons in one timeslot
//         teacherUnavailabilityCost   lessons in a timeslot their teacher cannot take
//   soft  teacherRoomChangeCost       pairs of a teacher's lessons in different rooms
//         teacherTimeEfficiencyCost   pairs of a teacher's lessons in consecutive periods of a day,
//                                     counted negative (a reward)
//         classSubjectRepeatCost      pairs of a group's lessons of one subject in
//                                     consecutive periods
class ScoreCalculator {
public:
    static Score score(Timetable& table);

    // Builds the dense ids, the next and previous period of every timeslot and the flat table of
    // teacherUnavailable. Does nothing on a table already prepared. Scoring and solving call it.
    static void prepare(Timetable& table);

    // C(n, 2).
    static std::int64_t pairs(std::int64_t n) { return n * (n - 1) / 2; }

private:
    static bool teacherUnavailableAt(const Timetable& table, int teacherId, int timeslotIndex) {
        return table.teacherUnavailableFlat[static_cast<std::size_t>(teacherId) *
                                                    table.timeslotCount() +
                                            timeslotIndex] != 0;
    }
};

}  // namespace st

#endif  // ST_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
