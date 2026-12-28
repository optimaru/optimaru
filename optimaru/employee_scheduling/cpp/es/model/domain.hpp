#ifndef ES_DOMAIN_HPP
#define ES_DOMAIN_HPP

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/score/score.hpp"
#include "optimaru/solution/solution_traits.hpp"

namespace es {

// Whole minutes from day 0, 00:00. A date is a day index, minutes / MINUTES_PER_DAY. Times are
// never negative (ScoreCalculator::prepare refuses them), so day 0 is the first day, history
// included.
using Minutes = std::int64_t;
using DayIndex = std::int64_t;

constexpr Minutes MINUTES_PER_DAY = 24 * 60;

// The last day a shift may touch, about 100 years. Tables per day span the whole schedule, and one
// far-off shift would size them all.
constexpr DayIndex MAX_DAY = 36525;

inline DayIndex dayOf(Minutes m) { return m / MINUTES_PER_DAY; }

// hard holds whole numbers; soft may be a fraction, because of the fairness.
using Score = optimaru::Score;

// A person; the date sets hold day indices.
struct Employee {
    std::string name;
    std::set<std::string> skills;
    std::set<DayIndex> unavailableDates;
    std::set<DayIndex> undesiredDates;
    std::set<DayIndex> desiredDates;
    // (day, location) pairs the employee asks for (DesiredShiftCost). desiredDates is about any
    // work that day. Placed after the five fields above, so that five-value brace initializers
    // still compile.
    std::set<std::pair<DayIndex, std::string>> desiredShifts;

    // Set by ScoreCalculator::prepare: one bit per skill the employee has. Last, for the same
    // reason.
    std::uint64_t skillMask = 0;
};

// A shift for one employee. employeeIndex is the decision (-1 = unassigned).
struct Shift {
    std::string id;
    Minutes start = 0;
    Minutes end = 0;
    std::string location;
    std::string requiredSkill;

    int employeeIndex = -1;  // the decision (-1 = unassigned)

    // Keeps its employee: history from the period before, or a settled assignment. Scored, never
    // moved.
    bool pinned = false;

    // Set by ScoreCalculator::prepare. Last, so that six-value brace initializers still compile.
    int startDay = 0;                    // dayOf(start), saves a division per pair
    int endDay = 0;                      // dayOf(end)
    std::uint64_t requiredSkillBit = 0;  // single bit for requiredSkill's id
};

// The problem and its solution.
struct EmployeeSchedule {
    std::vector<Employee> employees;
    std::vector<Shift> shifts;
    Score score;
};

}  // namespace es

// The entities are the shifts, the decision is Shift::employeeIndex, the values are the employees.
template <>
struct optimaru::SolutionTraits<es::EmployeeSchedule> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const es::EmployeeSchedule& s) {
        return static_cast<int>(s.shifts.size());
    }
    static int value_count(const es::EmployeeSchedule& s) {
        return static_cast<int>(s.employees.size());
    }
    static int value_of(const es::EmployeeSchedule& s, int shiftIndex) {
        return s.shifts[shiftIndex].employeeIndex;
    }
    static void assign(es::EmployeeSchedule& s, int shiftIndex, int employeeIndex) {
        s.shifts[shiftIndex].employeeIndex = employeeIndex;
    }
    static bool is_pinned(const es::EmployeeSchedule& s, int shiftIndex) {
        return s.shifts[shiftIndex].pinned;
    }
};

#endif  // ES_DOMAIN_HPP
