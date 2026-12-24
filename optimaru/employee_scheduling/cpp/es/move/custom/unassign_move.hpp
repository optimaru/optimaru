#ifndef ES_MOVE_CUSTOM_UNASSIGN_MOVE_HPP
#define ES_MOVE_CUSTOM_UNASSIGN_MOVE_HPP

#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "es/model/domain.hpp"
#include "es/move/custom/window_swap.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace es {

// Sets a shift to unassigned (employeeIndex = -1). The generic change/swap
// moves only ever pick a real employee (the value range is the employee list),
// so without this the search can never empty a slot. Late Acceptance keeps an
// unassignment only if it improves the score.
//
// Targeted selection: among a random sample of assigned shifts (whose coverage
// group still has >= 2 assigned, so emptying keeps at least one), prefer the
// most worthwhile to empty — first any shift falling on the assignee's
// undesired day (removing a preference penalty), then the most over-staffed
// coverage group (day + location). Beats blind random unassignment: it aims
// straight at the slots whose emptying tends to improve the score.
//
// While an employee has a hard violation, one step in twenty empties one of
// that employee's shifts instead, the last one of its group included: with
// too few people for the shifts, leaving a shift open is the only way out of
// the violation. Without such an employee no random number is drawn for this.
//
// The solver hands in the calculator's getters (solver.cpp, registerMoves). A
// build that registers the move itself does not see the calculator and may
// leave them out, as before the move took them: with the empty getters nobody
// counts as penalized, so every step is the targeted selection above.
class UnassignMove final : public optimaru::MoveOperator<EmployeeSchedule> {
public:
    explicit UnassignMove(const EmployeeSchedule& schedule,
                          PenalizedGetter penalized = noPenalizedEmployees(),
                          ShiftsOfGetter shiftsOf = noShiftsOf())
        : penalized_(std::move(penalized)), shiftsOf_(std::move(shiftsOf)) {
        std::map<std::pair<int, std::string>, int> gidx;
        groupOf_.assign(schedule.shifts.size(), -1);
        for (std::size_t i = 0; i < schedule.shifts.size(); ++i) {
            std::pair<int, std::string> key(schedule.shifts[i].startDay,
                                            schedule.shifts[i].location);
            auto it = gidx.find(key);
            int g;
            if (it == gidx.end()) {
                g = static_cast<int>(groups_.size());
                gidx.emplace(key, g);
                groups_.emplace_back();
            } else {
                g = it->second;
            }
            groupOf_[i] = g;
            groups_[g].push_back(static_cast<int>(i));
        }
    }

    const char* name() const override { return "employeeUnassign"; }
    bool may_unassign() const override { return true; }

    bool apply(optimaru::OperatorContext<EmployeeSchedule>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        EmployeeSchedule& schedule = ctx.editor.solution();
        const int n = static_cast<int>(schedule.shifts.size());
        if (n == 0) return false;
        const int hotShift = drawShiftOfPenalizedEmployee(schedule, rng);
        if (hotShift >= 0) {
            unassign(ctx, hotShift, entities);
            return true;
        }
        int best = -1;
        long bestWorth = -1;
        for (int attempt = 0; attempt < 24; ++attempt) {
            const int shift = static_cast<int>(rng() % static_cast<std::uint64_t>(n));
            if (schedule.shifts[shift].pinned) continue;  // never unassign a pinned shift
            const int emp = schedule.shifts[shift].employeeIndex;
            if (emp < 0) continue;
            const std::vector<int>& group = groups_[groupOf_[shift]];
            int occ = 0;
            for (int g : group)
                if (schedule.shifts[g].employeeIndex >= 0) ++occ;
            if (occ < 2) continue;  // keep at least one assigned in the group
            const bool undesired = schedule.employees[emp].undesiredDates.count(
                                           schedule.shifts[shift].startDay) > 0;
            const long worth = (undesired ? 1000 : 0) + occ;
            if (worth > bestWorth) {
                bestWorth = worth;
                best = shift;
            }
        }
        if (best < 0) return false;
        unassign(ctx, best, entities);
        return true;
    }

    void undo_last(optimaru::OperatorContext<EmployeeSchedule>& ctx) override {
        ctx.editor.assign(lastShift_, lastOldEmployee_);
    }

private:
    // -1 when nobody has a hard violation, on the other steps, or when the
    // drawn shift is pinned.
    int drawShiftOfPenalizedEmployee(const EmployeeSchedule& schedule, std::mt19937_64& rng) const {
        const std::vector<int>& penalized = penalized_();
        if (penalized.empty() || optimaru::random_unit(rng) >= kPenalizedShare) return -1;
        const std::vector<int>& shifts = shiftsOf_(penalized[rng() % penalized.size()]);
        if (shifts.empty()) return -1;
        const int shift = shifts[rng() % shifts.size()];
        return pinnedShift(schedule, shift) ? -1 : shift;
    }

    void unassign(optimaru::OperatorContext<EmployeeSchedule>& ctx, int shift,
                  std::vector<int>& entities) {
        lastShift_ = shift;
        lastOldEmployee_ = ctx.editor.solution().shifts[shift].employeeIndex;
        ctx.editor.assign(shift, -1);
        entities.push_back(shift);
    }

    // Shares of 0.2 and 0.5 leave more shifts open than the violations need at
    // a short budget. Shares below 0.05 were not measured.
    static constexpr double kPenalizedShare = 0.05;

    PenalizedGetter penalized_;
    ShiftsOfGetter shiftsOf_;
    std::vector<std::vector<int>> groups_;  // coverage group -> shift indices
    std::vector<int> groupOf_;              // shift -> group
    int lastShift_ = -1;
    int lastOldEmployee_ = -1;
};

}  // namespace es

#endif  // ES_MOVE_CUSTOM_UNASSIGN_MOVE_HPP
