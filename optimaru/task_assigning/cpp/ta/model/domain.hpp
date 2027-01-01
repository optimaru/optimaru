#ifndef TA_DOMAIN_HPP
#define TA_DOMAIN_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/levels.hpp"

namespace ta {

using Minutes = std::int64_t;

constexpr Minutes kNullTime = -1;  // startTime of an unassigned task

// The score has four levels, the engine's (int64 hard, double soft) two:
//
//   hard   requiredSkillCost        missing skills
//   soft0  unassignedTasksCost      unassigned tasks (Level::Medium)
//   soft1  squaredMakespanCost      squared end time per employee
//   soft2  priority end times       end time x 4 / x 2 / x 1
//
//   engine.hard = hard * kMissingSkillUnit + soft0
//   engine.soft = soft1 * kMakespanUnit + soft2
//
// Medium folds in below hard: a missing skill outweighs 10^9 unassigned tasks. soft1 and soft2
// share the soft level, and the default weight of squaredMakespanCost is kMakespanUnit, which keeps
// soft1 above soft2.
//
// All costs are integers. The order of the levels holds while |soft0| < 10^9, |soft1| < 9 * 10^8
// (then engine.soft is exact in a double) and |soft2| < 10^7, enough for a horizon of tens of
// thousands of minutes.
//
// The engine's feasible() (engine.hard >= 0) also asks for soft0 == 0. That holds after every
// construction, which assigns all tasks.
constexpr std::int64_t kMissingSkillUnit = 1000000000LL;
constexpr std::int64_t kMakespanUnit = 10000000LL;
constexpr optimaru::MediumFold kMediumFold = optimaru::MediumFold::below_hard(kMissingSkillUnit);

struct Score {
    std::int64_t hard = 0;   // hard[0]: missing skills
    std::int64_t soft0 = 0;  // soft[0]: unassigned tasks (the medium level)
    std::int64_t soft1 = 0;  // soft[1]: sum of employee endTime^2
    std::int64_t soft2 = 0;  // soft[2]: priority-weighted task end times

    bool feasible() const { return hard >= 0; }

    // Above every score: as a target, it is never reached.
    static Score unreachable() {
        return {std::numeric_limits<std::int64_t>::max(), std::numeric_limits<std::int64_t>::max(),
                std::numeric_limits<std::int64_t>::max(), std::numeric_limits<std::int64_t>::max()};
    }

    bool operator<(const Score& o) const {
        if (hard != o.hard) return hard < o.hard;
        if (soft0 != o.soft0) return soft0 < o.soft0;
        if (soft1 != o.soft1) return soft1 < o.soft1;
        return soft2 < o.soft2;
    }
    bool operator>(const Score& o) const { return o < *this; }
    bool operator<=(const Score& o) const { return !(o < *this); }
    bool operator>=(const Score& o) const { return !(*this < o); }
    bool operator==(const Score& o) const {
        return hard == o.hard && soft0 == o.soft0 && soft1 == o.soft1 && soft2 == o.soft2;
    }

    // For example [0]hard/[0/-3725/-77]soft.
    std::string str() const {
        return "[" + std::to_string(hard) + "]hard/[" + std::to_string(soft0) + "/" +
               std::to_string(soft1) + "/" + std::to_string(soft2) + "]soft";
    }
};

inline optimaru::Score toEngineScore(const Score& s) {
    return kMediumFold.to_engine(s.hard, static_cast<double>(s.soft0),
                                 static_cast<double>(s.soft1) * static_cast<double>(kMakespanUnit) +
                                         static_cast<double>(s.soft2));
}

// A target score in engine terms. kNoLevelFloor (INT64_MIN) on soft1 or soft2 means no floor on the
// soft levels: only hard and soft0 are compared. stop_at_first_feasible passes (0, 0,
// kNoLevelFloor, kNoLevelFloor). Any other limit folds as a score.
using optimaru::kNoLevelFloor;

inline optimaru::Score toEngineScoreLimit(const Score& limit) {
    if (limit.soft1 == kNoLevelFloor || limit.soft2 == kNoLevelFloor)
        return {toEngineScore({limit.hard, limit.soft0, 0, 0}).hard,
                -std::numeric_limits<double>::infinity()};
    return toEngineScore(limit);
}

// Inverse of toEngineScore, exact because every level is an integer <= 0.
inline Score fromEngineScore(const optimaru::Score& e) {
    const std::int64_t combinedSoft = optimaru::round_score_level(e.soft, "soft");
    return {e.hard / kMissingSkillUnit, e.hard % kMissingSkillUnit, combinedSoft / kMakespanUnit,
            combinedSoft % kMakespanUnit};
}

// Affinity of an employee for a customer: it multiplies the base duration (1 to 4).
enum class Affinity {
    NONE,    // multiplier 4
    LOW,     // multiplier 3
    MEDIUM,  // multiplier 2
    HIGH     // multiplier 1
};

inline int durationMultiplier(Affinity affinity) {
    switch (affinity) {
        case Affinity::HIGH:
            return 1;
        case Affinity::MEDIUM:
            return 2;
        case Affinity::LOW:
            return 3;
        case Affinity::NONE:
        default:
            return 4;
    }
}

enum class Priority { MINOR, MAJOR, CRITICAL };

struct Customer {
    std::string id;
    std::string name;
};

struct TaskType {
    std::string code;
    std::string title;
    Minutes baseDuration = 0;  // minutes
    std::vector<std::string> requiredSkills;
};

// A task. employee and startTime are derived from the task lists:
//
//   startTime  kNullTime when unassigned, minStartTime for the first of a list, then
//              max(previous endTime, minStartTime)
//   endTime    startTime + baseDuration * affinity multiplier
struct Task {
    std::string id;
    int taskType = -1;  // index into TaskAssigningSolution::taskTypes
    int indexInTaskType = 0;
    int customer = -1;  // index into TaskAssigningSolution::customers
    Minutes minStartTime = 0;
    Priority priority = Priority::MINOR;

    // Set by ScoreCalculator::updateShadowVariables.
    int employee = -1;  // -1 == unassigned
    Minutes startTime = kNullTime;
};

// An employee. `tasks` is the decision variable: the task indices they do back to back, in order. A
// task in no list is unassigned.
struct Employee {
    std::string id;
    std::string fullName;
    std::vector<std::string> skills;
    // By customer index; a missing entry means Affinity::NONE.
    std::vector<Affinity> affinityByCustomer;
    std::vector<int> tasks;  // task indices in order: the decision

    Affinity affinity(int customerIndex) const {
        if (customerIndex < 0 || customerIndex >= static_cast<int>(affinityByCustomer.size()))
            return Affinity::NONE;
        return affinityByCustomer[customerIndex];
    }
};

// The problem and its solution.
struct TaskAssigningSolution {
    std::vector<TaskType> taskTypes;
    std::vector<Customer> customers;
    std::vector<Task> tasks;
    std::vector<Employee> employees;

    Score score;

    // The duration of `task` when `employeeIndex` does it; unassigned counts as NONE (x 4).
    Minutes taskDuration(const Task& task, int employeeIndex) const {
        const Affinity affinity = employeeIndex < 0
                                          ? Affinity::NONE
                                          : employees[employeeIndex].affinity(task.customer);
        return taskTypes[task.taskType].baseDuration * durationMultiplier(affinity);
    }

    // The skills the task's type requires and the employee lacks. Depends on the type alone.
    int missingSkillCount(const Task& task, int employeeIndex) const {
        return missingSkillCount(task.taskType, employeeIndex);
    }

    int missingSkillCount(int taskType, int employeeIndex) const {
        if (employeeIndex < 0) return 0;
        const Employee& employee = employees[employeeIndex];
        int count = 0;
        for (const std::string& skill : taskTypes[taskType].requiredSkills) {
            bool found = false;
            for (const std::string& owned : employee.skills) {
                if (owned == skill) {
                    found = true;
                    break;
                }
            }
            if (!found) ++count;
        }
        return count;
    }
};

}  // namespace ta

// The lists are the employees' task sequences, the elements are the tasks. A task in no list is
// unassigned.
template <>
struct optimaru::SolutionTraits<ta::TaskAssigningSolution> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;
    static int list_count(const ta::TaskAssigningSolution& s) {
        return static_cast<int>(s.employees.size());
    }
    static int element_count(const ta::TaskAssigningSolution& s) {
        return static_cast<int>(s.tasks.size());
    }
    static int list_size(const ta::TaskAssigningSolution& s, int listIndex) {
        return static_cast<int>(s.employees[listIndex].tasks.size());
    }
    static int element_at(const ta::TaskAssigningSolution& s, int listIndex, int position) {
        return s.employees[listIndex].tasks[position];
    }
    static void insert_element(ta::TaskAssigningSolution& s, int listIndex, int position,
                               int element) {
        std::vector<int>& tasks = s.employees[listIndex].tasks;
        tasks.insert(tasks.begin() + position, element);
    }
    static int remove_element(ta::TaskAssigningSolution& s, int listIndex, int position) {
        std::vector<int>& tasks = s.employees[listIndex].tasks;
        const int element = tasks[position];
        tasks.erase(tasks.begin() + position);
        return element;
    }
    static void reverse_segment(ta::TaskAssigningSolution& s, int listIndex, int first, int last) {
        std::vector<int>& tasks = s.employees[listIndex].tasks;
        std::reverse(tasks.begin() + first, tasks.begin() + last + 1);
    }
};

// unassignedTasksCost (Level::Medium) folds in below hard.
template <>
struct optimaru::MediumFoldOf<ta::TaskAssigningSolution> {
    static constexpr optimaru::MediumFold value = ta::kMediumFold;
};

#endif  // TA_DOMAIN_HPP
