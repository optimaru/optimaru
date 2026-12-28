#ifndef ES_MOVE_CUSTOM_ELIGIBLE_EMPLOYEES_HPP
#define ES_MOVE_CUSTOM_ELIGIBLE_EMPLOYEES_HPP

// Who may work a shift, in a header so that a move of a build's own
// (docs/build-extensions.md, "A build's own moves") can draw from the same pools as
// the use case's guided moves, its value hint, its seeding and its repairs
// (solver.cpp).

#include <vector>

#include "es/model/domain.hpp"
#include "es/score/calculation/score_calculator.hpp"

namespace es {

// Per shift, the employees that can work it without a hard violation of their
// own: they have the shift's required skill (any employee when it requires
// none) and the shift has no minute on any of their unavailable dates (not on
// leave). In ascending employee index. O(shifts x employees).
inline std::vector<std::vector<int>> buildEligibleEmployees(const EmployeeSchedule& schedule) {
    const int shiftCount = static_cast<int>(schedule.shifts.size());
    const int employeeCount = static_cast<int>(schedule.employees.size());
    std::vector<std::vector<int>> eligible(shiftCount);
    for (int i = 0; i < shiftCount; ++i) {
        const Shift& sh = schedule.shifts[i];
        for (int e = 0; e < employeeCount; ++e) {
            const Employee& emp = schedule.employees[e];
            if ((sh.requiredSkillBit == 0 || (emp.skillMask & sh.requiredSkillBit) != 0) &&
                ScoreCalculator::overlapWithDates(sh, emp.unavailableDates) == 0) {
                eligible[i].push_back(e);
            }
        }
    }
    return eligible;
}

}  // namespace es

#endif  // ES_MOVE_CUSTOM_ELIGIBLE_EMPLOYEES_HPP
