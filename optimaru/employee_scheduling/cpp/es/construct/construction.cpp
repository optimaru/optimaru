#include "es/construct/construction.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <vector>

#include "es/move/custom/eligible_employees.hpp"
#include "optimaru/utils/bits.hpp"

namespace es {

void seedDayAwareInitialRoster(const Solver::Config& config, EmployeeSchedule& schedule) {
    if (!config.guided_moves || !config.employee_greedy_construction || schedule.shifts.empty() ||
        schedule.employees.empty()) {
        return;
    }
    bool hasUnassigned = false;
    int horizon = 0;
    for (const Shift& shift : schedule.shifts) {
        if (shift.employeeIndex < 0) hasUnassigned = true;
        horizon = std::max(horizon, shift.startDay + 1);
    }
    if (!hasUnassigned || horizon <= 0) return;

    const int employeeCount = static_cast<int>(schedule.employees.size());
    const std::vector<std::vector<int>> eligible = buildEligibleEmployees(schedule);
    std::vector<std::vector<int>> shiftsByDay(horizon);
    for (int s = 0; s < static_cast<int>(schedule.shifts.size()); ++s) {
        const int day = schedule.shifts[s].startDay;
        if (day >= 0 && day < horizon) shiftsByDay[day].push_back(s);
    }

    std::vector<int> consecutive(employeeCount, 0);
    std::vector<int> load(employeeCount, 0);
    std::vector<char> workedToday(employeeCount, 0);
    for (int day = 0; day < horizon; ++day) {
        std::fill(workedToday.begin(), workedToday.end(), 0);
        for (int shift : shiftsByDay[day]) {
            const int employee = schedule.shifts[shift].employeeIndex;
            if (employee >= 0 && employee < employeeCount) {
                workedToday[employee] = 1;
                ++load[employee];
            }
        }

        std::vector<int> unassigned;
        for (int shift : shiftsByDay[day]) {
            if (schedule.shifts[shift].employeeIndex < 0) unassigned.push_back(shift);
        }
        std::sort(unassigned.begin(), unassigned.end(), [&](int a, int b) {
            const std::size_t ea = eligible[a].size();
            const std::size_t eb = eligible[b].size();
            if (ea != eb) return ea < eb;  // scarce skills first
            return a < b;
        });

        for (int shift : unassigned) {
            int bestEmployee = -1;
            bool bestWouldExceed = true;
            bool bestUndesired = true;
            int bestRun = std::numeric_limits<int>::max();
            int bestFlexibility = std::numeric_limits<int>::max();
            int bestLoad = std::numeric_limits<int>::max();
            for (int employee : eligible[shift]) {
                if (employee < 0 || employee >= employeeCount || workedToday[employee]) continue;
                const bool wouldExceed =
                        consecutive[employee] >= config.employee_run_repair_max_days;
                // Do not start an employee on a day they would rather have off. Ranked just below
                // the cap on consecutive days, above the balance of the load.
                const bool undesiredToday =
                        schedule.employees[employee].undesiredDates.count(day) > 0;
                const int run = consecutive[employee];
                const int flexibility = optimaru::bit_count(schedule.employees[employee].skillMask);
                const int employeeLoad = load[employee];
                const bool better =
                        bestEmployee < 0 || wouldExceed < bestWouldExceed ||
                        (wouldExceed == bestWouldExceed &&
                         (undesiredToday < bestUndesired ||
                          (undesiredToday == bestUndesired &&
                           (run < bestRun || (run == bestRun && (flexibility < bestFlexibility ||
                                                                 (flexibility == bestFlexibility &&
                                                                  employeeLoad < bestLoad)))))));
                if (better) {
                    bestEmployee = employee;
                    bestWouldExceed = wouldExceed;
                    bestUndesired = undesiredToday;
                    bestRun = run;
                    bestFlexibility = flexibility;
                    bestLoad = employeeLoad;
                }
            }
            if (bestEmployee >= 0) {
                schedule.shifts[shift].employeeIndex = bestEmployee;
                workedToday[bestEmployee] = 1;
                ++load[bestEmployee];
            }
        }

        for (int employee = 0; employee < employeeCount; ++employee) {
            consecutive[employee] = workedToday[employee] ? consecutive[employee] + 1 : 0;
        }
    }
}

}  // namespace es
