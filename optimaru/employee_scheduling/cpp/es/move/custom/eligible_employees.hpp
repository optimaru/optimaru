#ifndef ES_MOVE_CUSTOM_ELIGIBLE_EMPLOYEES_HPP
#define ES_MOVE_CUSTOM_ELIGIBLE_EMPLOYEES_HPP

// Who may work a shift. A header, so that a build's own moves (docs/build-extensions.md) can use
// the same pools as solver.cpp.

#include <vector>

#include "es/model/domain.hpp"
#include "es/score/calculation/score_calculator.hpp"

namespace es {

// Per shift, the employees who have its skill (anyone when it needs none) and are available on all
// its minutes, in ascending order. O(shifts x employees).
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
