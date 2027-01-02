#include "es/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "es/constraints.hpp"
#include "optimaru/utils/unique_ids.hpp"

namespace es {

void ScoreCalculator::prepare(EmployeeSchedule& schedule) {
    // Results name shifts and employees by these.
    optimaru::require_unique_ids(schedule.shifts, "shift");
    optimaru::require_unique_keys(schedule.employees, &Employee::name, "employee", "name");

    const int employeeCount = static_cast<int>(schedule.employees.size());
    std::unordered_map<std::string, int> skillId;
    for (Shift& sh : schedule.shifts) {
        // The constraints index tables per day by these without a check.
        if (sh.start < 0 || sh.end <= sh.start || dayOf(sh.end) > MAX_DAY) {
            throw std::invalid_argument("shift '" + sh.id + "': need 0 <= start < end up to day " +
                                        std::to_string(MAX_DAY) +
                                        ", got start=" + std::to_string(sh.start) +
                                        ", end=" + std::to_string(sh.end));
        }
        // The calculators index the employees by this without a check.
        if (sh.employeeIndex < -1 || sh.employeeIndex >= employeeCount) {
            throw std::invalid_argument("shift '" + sh.id + "': employee_index " +
                                        std::to_string(sh.employeeIndex) + " is out of range -1.." +
                                        std::to_string(employeeCount - 1));
        }
        // Nothing may place a pinned shift.
        if (sh.pinned && sh.employeeIndex < 0) {
            throw std::invalid_argument("shift '" + sh.id + "' is pinned but has no employee");
        }
        // No skill required: bit 0, which matches everyone.
        sh.requiredSkillBit = 0;
        if (!sh.requiredSkill.empty()) {
            const int id = skillId.emplace(sh.requiredSkill, static_cast<int>(skillId.size()))
                                   .first->second;
            if (id >= 64) {
                throw std::invalid_argument("shifts require more than 64 distinct skills");
            }
            sh.requiredSkillBit = 1ULL << id;
        }
        sh.startDay = static_cast<int>(dayOf(sh.start));
        sh.endDay = static_cast<int>(dayOf(sh.end));
    }
    // Only required skills get a bit; the others cannot change a score.
    for (Employee& e : schedule.employees) {
        std::uint64_t mask = 0;
        for (const std::string& sk : e.skills) {
            auto it = skillId.find(sk);
            if (it != skillId.end()) mask |= (1ULL << it->second);
        }
        e.skillMask = mask;
    }
}

Minutes ScoreCalculator::minutesOnDay(const Shift& shift, DayIndex day) {
    Minutes dayStart = day * MINUTES_PER_DAY;
    // A day counts up to 23:59: a shift that reaches midnight loses its last minute there.
    Minutes lo = std::max(shift.start, dayStart);
    Minutes hi = std::min(shift.end, dayStart + MINUTES_PER_DAY);
    if (hi >= dayStart + MINUTES_PER_DAY) {
        hi = dayStart + MINUTES_PER_DAY - 1;
    }
    return std::max<Minutes>(0, hi - lo);
}

Minutes ScoreCalculator::overlapWithDates(const Shift& shift, const std::set<DayIndex>& dates) {
    if (dates.empty()) return 0;
    Minutes total = 0;
    if (dates.count(shift.startDay)) total += minutesOnDay(shift, shift.startDay);
    if (shift.endDay != shift.startDay && dates.count(shift.endDay))
        total += minutesOnDay(shift, shift.endDay);
    return total;
}

Score ScoreCalculator::score(EmployeeSchedule& schedule) {
    prepare(schedule);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
    return schedule.score;
}

}  // namespace es
