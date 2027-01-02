#ifndef ES_MOVE_CUSTOM_PENALIZED_EMPLOYEES_HPP
#define ES_MOVE_CUSTOM_PENALIZED_EMPLOYEES_HPP

// Shifts of the employees with a hard violation, which the moves and the ruin try first.
//
// The solver passes getters for those employees and for their shifts. A build that does not see the
// calculator uses noPenalizedEmployees() and noShiftsOf(): every seed shift is then a uniform draw.
// A getter returns a reference, so the list must outlive the call: a lambda that returns a vector
// by value compiles, but the move then reads a destroyed temporary.

#include <cstdint>
#include <functional>
#include <random>
#include <vector>

#include "es/model/domain.hpp"
#include "optimaru/utils/random.hpp"

namespace es {

// The employees with a hard violation, and the shifts of one employee.
using PenalizedGetter = std::function<const std::vector<int>&()>;
using ShiftsOfGetter = std::function<const std::vector<int>&(int)>;

// Getters for a move registered without the calculator.
inline PenalizedGetter noPenalizedEmployees() {
    return []() -> const std::vector<int>& {
        static const std::vector<int> none;
        return none;
    };
}
inline ShiftsOfGetter noShiftsOf() {
    return [](int) -> const std::vector<int>& {
        static const std::vector<int> none;
        return none;
    };
}

// Moves never pick a pinned shift.
inline bool pinnedShift(const EmployeeSchedule& schedule, int i) {
    return i >= 0 && schedule.shifts[i].pinned;
}

// A movable shift: with `probability` one of a random employee with a hard violation, if there is
// one, else a uniform draw. -1 when every shift is pinned.
inline int randomShiftFromHotEmployee(const EmployeeSchedule& schedule,
                                      const PenalizedGetter& penalized,
                                      const ShiftsOfGetter& shiftsOf, std::mt19937_64& rng,
                                      double probability) {
    if (schedule.shifts.empty()) return -1;
    const std::vector<int>& hot = penalized();
    if (!hot.empty() && optimaru::random_unit(rng) < probability) {
        const std::vector<int>& list = shiftsOf(hot[rng() % hot.size()]);
        if (!list.empty()) {
            const int s = list[rng() % list.size()];
            if (!pinnedShift(schedule, s)) return s;
        }
    }
    const int n = static_cast<int>(schedule.shifts.size());
    for (int t = 0; t < 8; ++t) {
        const int s = static_cast<int>(rng() % static_cast<std::uint64_t>(n));
        if (!pinnedShift(schedule, s)) return s;
    }
    for (int s = 0; s < n; ++s)
        if (!pinnedShift(schedule, s)) return s;
    return -1;  // every shift is pinned
}

}  // namespace es

#endif  // ES_MOVE_CUSTOM_PENALIZED_EMPLOYEES_HPP
