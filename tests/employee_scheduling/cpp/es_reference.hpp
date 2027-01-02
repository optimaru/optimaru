// The independent recompute of a roster at the default constraints, for the C++ tests.
#ifndef ES_REFERENCE_HPP
#define ES_REFERENCE_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <vector>

#include "es/model/domain.hpp"
#include "es/score/calculation/score_calculator.hpp"
#include "es/score/constraint/desired_day_cost.hpp"
#include "es/score/constraint/employee_unavailability_cost.hpp"
#include "es/score/constraint/max_one_shift_per_day_cost.hpp"
#include "es/score/constraint/min_rest_cost.hpp"
#include "es/score/constraint/required_skill_cost.hpp"
#include "es/score/constraint/shift_count_imbalance_cost.hpp"
#include "es/score/constraint/shift_overlap_cost.hpp"
#include "es/score/constraint/undesired_day_cost.hpp"
#include "optimaru/score/levels.hpp"

namespace es::reference {

// Sums the eight default constraints without weights. These asserts fail when a default weight or
// level changes.
static_assert(RequiredSkillCost::kDefaultWeight == 1.0 &&
                      EmployeeUnavailabilityCost::kDefaultWeight == 1.0 &&
                      ShiftOverlapCost::kDefaultWeight == 1.0 &&
                      MaxOneShiftPerDayCost::kDefaultWeight == 1.0 &&
                      MinRestCost::kDefaultWeight == 1.0 &&
                      UndesiredDayCost::kDefaultWeight == 1.0 &&
                      DesiredDayCost::kDefaultWeight == 1.0 &&
                      ShiftCountImbalanceCost::kDefaultWeight == 1.0,
              "the reference assumes weight 1 for every default constraint");
static_assert(RequiredSkillCost::kDefaultLevel == optimaru::Level::Hard &&
                      EmployeeUnavailabilityCost::kDefaultLevel == optimaru::Level::Hard &&
                      ShiftOverlapCost::kDefaultLevel == optimaru::Level::Hard &&
                      MaxOneShiftPerDayCost::kDefaultLevel == optimaru::Level::Hard &&
                      MinRestCost::kDefaultLevel == optimaru::Level::Hard &&
                      UndesiredDayCost::kDefaultLevel == optimaru::Level::Soft &&
                      DesiredDayCost::kDefaultLevel == optimaru::Level::Soft &&
                      ShiftCountImbalanceCost::kDefaultLevel == optimaru::Level::Soft,
              "the reference puts the first five defaults on hard, the rest on soft");

inline constexpr Minutes kMinRestMinutes = 10 * 60;

inline Minutes minutesOnDay(const Shift& shift, DayIndex day) {
    Minutes dayStart = day * MINUTES_PER_DAY;
    // A day counts up to 23:59: a shift that reaches midnight loses its last minute there.
    Minutes lo = std::max(shift.start, dayStart);
    Minutes hi = std::min(shift.end, dayStart + MINUTES_PER_DAY);
    if (hi >= dayStart + MINUTES_PER_DAY) {
        hi = dayStart + MINUTES_PER_DAY - 1;
    }
    return std::max<Minutes>(0, hi - lo);
}

inline Minutes overlapWithDates(const Shift& shift, const std::set<DayIndex>& dates) {
    if (dates.empty()) return 0;
    Minutes total = 0;
    if (dates.count(shift.startDay)) total += minutesOnDay(shift, shift.startDay);
    if (shift.endDay != shift.startDay && dates.count(shift.endDay))
        total += minutesOnDay(shift, shift.endDay);
    return total;
}

inline std::int64_t shiftHardPenalty(const Employee& emp, const Shift& shift) {
    if (shift.pinned) return 0;  // settled history: the per-shift terms do not judge it
    std::int64_t p = 0;
    if (shift.requiredSkillBit != 0 && (emp.skillMask & shift.requiredSkillBit) == 0)
        p += 1;  // requiredSkillCost (bit 0 == no requirement)
    p += overlapWithDates(shift, emp.unavailableDates);  // employeeUnavailabilityCost
    return p;
}

inline std::int64_t shiftSoftDelta(const Employee& emp, const Shift& shift) {
    if (shift.pinned) return 0;                       // settled history, as in shiftHardPenalty
    return overlapWithDates(shift, emp.desiredDates)  // desiredDayCost (reward)
           - overlapWithDates(shift, emp.undesiredDates);  // undesiredDayCost (penalty)
}

inline std::int64_t pairHardPenalty(const Shift& a, const Shift& b) {
    std::int64_t p = 0;
    // shiftOverlapCost, in minutes.
    Minutes overlap = std::min(a.end, b.end) - std::max(a.start, b.start);
    if (overlap > 0) p += overlap;
    // maxOneShiftPerDayCost.
    if (a.startDay == b.startDay) p += 1;
    // minRestCost at 10 hours; a gap of zero counts.
    const Shift& early = (a.start <= b.start) ? a : b;
    const Shift& late = (a.start <= b.start) ? b : a;
    if (early.end <= late.start) {
        Minutes gap = late.start - early.end;
        if (gap < kMinRestMinutes) p += (kMinRestMinutes - gap);
    }
    return p;
}

// sqrt(sumSq - sum^2 / n), rounded to 6 significant figures.
inline double unfairness(long sum, long sumSq, std::size_t n) {
    const auto total = static_cast<double>(sum);
    const double ssd = static_cast<double>(sumSq) - total * total / static_cast<double>(n);
    char text[32];
    std::snprintf(text, sizeof text, "%.6g", std::sqrt(std::max(0.0, ssd)));
    return std::strtod(text, nullptr);
}

// Prepares the schedule; does not set its score.
inline Score score(EmployeeSchedule& schedule) {
    ScoreCalculator::prepare(schedule);
    Score score;
    const auto& shifts = schedule.shifts;
    const auto& employees = schedule.employees;

    std::vector<std::vector<int>> byEmployee(employees.size());
    for (int i = 0; i < static_cast<int>(shifts.size()); ++i) {
        int e = shifts[i].employeeIndex;
        if (e >= 0) byEmployee[e].push_back(i);
    }

    // Costs per shift; a pinned one adds nothing.
    for (const Shift& shift : shifts) {
        if (shift.employeeIndex < 0) continue;
        const Employee& emp = employees[shift.employeeIndex];
        score.hard -= shiftHardPenalty(emp, shift);
        score.soft += shiftSoftDelta(emp, shift);
    }

    // Costs per pair of one employee's shifts; pinned ones count.
    for (const std::vector<int>& group : byEmployee) {
        for (std::size_t a = 0; a < group.size(); ++a) {
            for (std::size_t b = a + 1; b < group.size(); ++b) {
                score.hard -= pairHardPenalty(shifts[group[a]], shifts[group[b]]);
            }
        }
    }

    // shiftCountImbalanceCost, over all employees.
    if (!employees.empty()) {
        long sum = 0, sumSq = 0;
        for (const auto& g : byEmployee) {
            long c = static_cast<long>(g.size());
            sum += c;
            sumSq += c * c;
        }
        score.soft -= unfairness(sum, sumSq, employees.size());
    }

    return score;
}

}  // namespace es::reference

#endif  // ES_REFERENCE_HPP
