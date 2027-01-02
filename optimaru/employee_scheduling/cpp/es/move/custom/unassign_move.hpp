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
#include "es/move/custom/penalized_employees.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace es {

// Leaves a shift open (employeeIndex = -1), which the change and swap moves never do.
//
// From a random sample of assigned shifts whose day and location keep at least one other, it takes
// first one on an undesired day of its employee, then one of the most overstaffed group.
//
// While an employee has a hard violation, one step in twenty opens one of that employee's shifts
// instead, even the last of its group: with too few people an open shift is the only way out.
// Without such an employee no random number is drawn for this. A build that registers the move
// without the calculator's getters gets the first selection only.
class UnassignMove final : public optimaru::MoveOperator<EmployeeSchedule> {
public:
    static constexpr const char* kSetting = "employee_unassign";
    static constexpr bool kDefaultOn = false;
    static constexpr const char* kDescription =
            "Leave a shift open, one from an overstaffed day and location or one of an "
            "employee with a hard violation. Useful only when an open shift costs less than "
            "a filled one, so put unassigned_shifts_cost on soft.";

    template <typename Context>
    static std::unique_ptr<UnassignMove> from(const Context& context) {
        return std::make_unique<UnassignMove>(context.schedule, context.penalized,
                                              context.shiftsOf);
    }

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
    // -1 when nobody has a hard violation, on the other steps, and when the drawn shift is pinned.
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

    // Larger shares (0.2, 0.5) leave more shifts open than needed at a short budget; smaller ones
    // were not measured.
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
