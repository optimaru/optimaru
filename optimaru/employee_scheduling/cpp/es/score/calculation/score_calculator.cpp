#include "es/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "es/score/constraint/desired_day_cost.hpp"
#include "es/score/constraint/employee_unavailability_cost.hpp"
#include "es/score/constraint/max_one_shift_per_day_cost.hpp"
#include "es/score/constraint/min_rest_cost.hpp"
#include "es/score/constraint/required_skill_cost.hpp"
#include "es/score/constraint/shift_count_imbalance_cost.hpp"
#include "es/score/constraint/shift_overlap_cost.hpp"
#include "es/score/constraint/undesired_day_cost.hpp"
#include "optimaru/score/constraint/fairness.hpp"
#include "optimaru/utils/unique_ids.hpp"

namespace es {

// The full recompute is the eight default components at their component
// defaults (constraints.hpp defaultConstraints()), summed without weights:
// every default weight is 1 and the levels are the ones below. The plugin
// tests check the two paths agree; these asserts keep the hand-written sums
// honest if a default ever moves.
static_assert(RequiredSkillCost::kDefaultWeight == 1.0 &&
                      EmployeeUnavailabilityCost::kDefaultWeight == 1.0 &&
                      ShiftOverlapCost::kDefaultWeight == 1.0 &&
                      MaxOneShiftPerDayCost::kDefaultWeight == 1.0 &&
                      MinRestCost::kDefaultWeight == 1.0 &&
                      UndesiredDayCost::kDefaultWeight == 1.0 &&
                      DesiredDayCost::kDefaultWeight == 1.0 &&
                      ShiftCountImbalanceCost::kDefaultWeight == 1.0,
              "the full recompute assumes weight 1 for every default constraint");
static_assert(RequiredSkillCost::kDefaultLevel == optimaru::Level::Hard &&
                      EmployeeUnavailabilityCost::kDefaultLevel == optimaru::Level::Hard &&
                      ShiftOverlapCost::kDefaultLevel == optimaru::Level::Hard &&
                      MaxOneShiftPerDayCost::kDefaultLevel == optimaru::Level::Hard &&
                      MinRestCost::kDefaultLevel == optimaru::Level::Hard &&
                      UndesiredDayCost::kDefaultLevel == optimaru::Level::Soft &&
                      DesiredDayCost::kDefaultLevel == optimaru::Level::Soft &&
                      ShiftCountImbalanceCost::kDefaultLevel == optimaru::Level::Soft,
              "the full recompute puts the first five defaults on hard, the rest on soft");

void ScoreCalculator::prepare(EmployeeSchedule& schedule) {
    // Results are read by shift id and name the employee of each shift, so both name one thing.
    optimaru::require_unique_ids(schedule.shifts, "shift");
    optimaru::require_unique_keys(schedule.employees, &Employee::name, "employee", "name");

    const int employeeCount = static_cast<int>(schedule.employees.size());
    std::unordered_map<std::string, int> skillId;
    for (Shift& sh : schedule.shifts) {
        // The rules index per-day tables by these day numbers without a check.
        if (sh.start < 0 || sh.end <= sh.start || dayOf(sh.end) > MAX_DAY) {
            throw std::invalid_argument("shift '" + sh.id + "': need 0 <= start < end up to day " +
                                        std::to_string(MAX_DAY) +
                                        ", got start=" + std::to_string(sh.start) +
                                        ", end=" + std::to_string(sh.end));
        }
        // Every calculator indexes the employee list by this without a check.
        if (sh.employeeIndex < -1 || sh.employeeIndex >= employeeCount) {
            throw std::invalid_argument("shift '" + sh.id + "': employee_index " +
                                        std::to_string(sh.employeeIndex) + " is out of range -1.." +
                                        std::to_string(employeeCount - 1));
        }
        // Nothing may place a pinned shift, so it has to arrive placed.
        if (sh.pinned && sh.employeeIndex < 0) {
            throw std::invalid_argument("shift '" + sh.id + "' is pinned but has no employee");
        }
        // Empty requiredSkill == no skill requirement: bit 0 (matches everyone,
        // never a miss). Don't intern "" as a phantom skill nobody holds.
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
    // Only required skills get a bit: one no shift asks for cannot change a score.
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
    // Whole minutes are counted up to 23:59, so the usable window ends one minute
    // short of midnight when a shift reaches or crosses the day boundary.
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

std::int64_t ScoreCalculator::shiftHardPenalty(const Employee& emp, const Shift& shift) {
    if (shift.pinned) return 0;  // settled history: the per-shift terms do not judge it
    std::int64_t p = 0;
    if (shift.requiredSkillBit != 0 && (emp.skillMask & shift.requiredSkillBit) == 0)
        p += 1;  // requiredSkillCost (bit 0 == no requirement)
    p += overlapWithDates(shift, emp.unavailableDates);  // employeeUnavailabilityCost
    return p;
}

std::int64_t ScoreCalculator::shiftSoftDelta(const Employee& emp, const Shift& shift) {
    if (shift.pinned) return 0;                       // settled history, as in shiftHardPenalty
    return overlapWithDates(shift, emp.desiredDates)  // desiredDayCost (reward)
           - overlapWithDates(shift, emp.undesiredDates);  // undesiredDayCost (penalty)
}

std::int64_t ScoreCalculator::pairHardPenalty(const Shift& a, const Shift& b) {
    std::int64_t p = 0;
    // shiftOverlapCost (overlap minutes).
    Minutes overlap = std::min(a.end, b.end) - std::max(a.start, b.start);
    if (overlap > 0) p += overlap;
    // maxOneShiftPerDayCost (precomputed day index avoids a division per pair).
    if (a.startDay == b.startDay) p += 1;
    // minRestCost at its default 10-hour threshold (a zero gap counts).
    const Shift& early = (a.start <= b.start) ? a : b;
    const Shift& late = (a.start <= b.start) ? b : a;
    if (early.end <= late.start) {
        Minutes gap = late.start - early.end;
        if (gap < MIN_REST_MINUTES) p += (MIN_REST_MINUTES - gap);
    }
    return p;
}

double ScoreCalculator::unfairnessFromAggregates(std::int64_t sumOfLoads, std::int64_t sumOfSquares,
                                                 int itemCount) {
    return optimaru::unfairnessFromAggregates(sumOfLoads, sumOfSquares, itemCount);
}

double ScoreCalculator::unfairness(const std::vector<long>& loads) {
    return optimaru::unfairness(loads);
}

Score ScoreCalculator::score(EmployeeSchedule& schedule) {
    prepare(schedule);
    Score score;
    const auto& shifts = schedule.shifts;
    const auto& employees = schedule.employees;

    std::vector<std::vector<int>> byEmployee(employees.size());
    for (int i = 0; i < static_cast<int>(shifts.size()); ++i) {
        int e = shifts[i].employeeIndex;
        if (e >= 0) byEmployee[e].push_back(i);
    }

    // Per-shift constraints (a pinned shift contributes nothing here).
    for (const Shift& shift : shifts) {
        if (shift.employeeIndex < 0) continue;
        const Employee& emp = employees[shift.employeeIndex];
        score.hard -= shiftHardPenalty(emp, shift);
        score.soft += shiftSoftDelta(emp, shift);
    }

    // Pairwise constraints (same employee; pinned shifts count).
    for (const std::vector<int>& group : byEmployee) {
        for (std::size_t a = 0; a < group.size(); ++a) {
            for (std::size_t b = a + 1; b < group.size(); ++b) {
                score.hard -= pairHardPenalty(shifts[group[a]], shifts[group[b]]);
            }
        }
    }

    // Soft: shiftCountImbalanceCost (all employees, including zero).
    if (!employees.empty()) {
        long sum = 0, sumSq = 0;
        for (const auto& g : byEmployee) {
            long c = static_cast<long>(g.size());
            sum += c;
            sumSq += c * c;
        }
        score.soft -= unfairnessFromAggregates(sum, sumSq, static_cast<int>(employees.size()));
    }

    schedule.score = score;
    return score;
}

}  // namespace es
